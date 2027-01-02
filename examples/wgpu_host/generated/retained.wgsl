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

override plainTextures : bool = false;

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
};

fn VOut_x24init_0( clip_2 : vec4<f32>,  frame_1 : vec4<f32>,  posEye_1 : vec3<f32>,  normalEye_1 : vec3<f32>,  color_3 : vec4<f32>,  posWorld_1 : vec3<f32>,  uv01_1 : vec4<f32>,  uv23_1 : vec4<f32>,  posLocal_1 : vec3<f32>,  normalLocal_1 : vec3<f32>,  tc3aFog_1 : vec4<f32>,  tc3b_1 : vec3<f32>,  tc3c_1 : vec3<f32>,  tc3d_1 : vec3<f32>,  weights_1 : vec4<f32>) -> VOut_0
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
    var o_0 : VOut_0 = VOut_x24init_0(_S15, _S15, _S16, _S16, _S15, _S16, _S15, _S15, _S16, _S16, _S15, _S16, _S16, _S16, _S15);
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
    if((((I_0.coords3_0) & (u32(32)))) != u32(0))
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

struct vertexInput_1
{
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
fn vs( _S24 : vertexInput_1) -> VOut_0
{
    var _S25 : Vertex_0 = Vertex_0( _S24.p_4, _S24.n_3, _S24.c_4, _S24.fogDepth_1, _S24.uv01_4, _S24.uv23_4, _S24.tc3a_1, _S24.tc3b_3, _S24.tc3c_3, _S24.tc3d_3, _S24.weights_4 );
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
    var o_1 : VOut_0 = VOut_x24init_0(_S48, _S48, _S49, _S49, _S48, _S49, _S48, _S48, _S49, _S49, _S48, _S49, _S49, _S49, _S48);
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
    var o_2 : VOut_0 = VOut_x24init_0(_S56, _S56, _S57, _S57, _S56, _S57, _S56, _S56, _S57, _S57, _S56, _S57, _S57, _S57, _S56);
    o_2.clip_1 = vec4<f32>(px_0 / F_0.viewport_0 * vec2<f32>(2.0f) - vec2<f32>(1.0f), z_0, 1.0f);
    var _S58 : vec3<f32> = vec3<f32>(t_2);
    o_2.posEye_0 = mix(a_3.posEye_2, b_3.posEye_2, _S58);
    o_2.normalEye_0 = mix(a_3.normalEye_2, b_3.normalEye_2, _S58);
    o_2.color_2 = mix(a_3.color_4, b_3.color_4, vec4<f32>(t_2));
    o_2.tc3aFog_0[i32(3)] = mix(a_3.fog_0, b_3.fog_0, t_2);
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

fn sampleTex_0( slot_15 : u32,  uv_5 : vec2<f32>,  dx_1 : vec2<f32>,  dy_1 : vec2<f32>) -> vec4<f32>
{
    if((T_0.t_0.data_5[slot_15].bound_0) == u32(0))
    {
        return vec4<f32>(1.0f);
    }
    var _S248 : f32 = dx_1.x;
    var _S249 : f32 = T_0.t_0.data_5[slot_15].size_0.x;
    var _S250 : f32 = dx_1.y;
    var _S251 : f32 = T_0.t_0.data_5[slot_15].size_0.y;
    var _S252 : f32 = sqrt(_S248 * _S248 * _S249 * _S249 + _S250 * _S250 * _S251 * _S251);
    var _S253 : f32 = dy_1.x;
    var _S254 : f32 = dy_1.y;
    var _S255 : f32 = sqrt(_S253 * _S253 * _S249 * _S249 + _S254 * _S254 * _S251 * _S251);
    var _S256 : f32 = max(_S252, _S255);
    var _S257 : f32 = max(min(_S252, _S255), 1.0f);
    var nearest_1 : bool;
    if((T_0.t_0.data_5[slot_15].mag_1) == u32(3))
    {
        nearest_1 = true;
    }
    else
    {
        nearest_1 = (T_0.t_0.data_5[slot_15].mag_1) == u32(4);
    }
    var low_0 : u32;
    var high_0 : u32;
    var between_0 : f32;
    var taps_0 : i32;
    if(!(_S256 <= 1.0f))
    {
        var taps_1 : i32 = i32(ceil(min(_S256 / _S257, clamp(T_0.t_0.data_5[slot_15].aniso_0, 1.0f, 16.0f))));
        var _S258 : u32 = T_0.t_0.data_5[slot_15].minf_0;
        if((T_0.t_0.data_5[slot_15].minf_0) == u32(5))
        {
            nearest_1 = true;
        }
        else
        {
            nearest_1 = _S258 == u32(6);
        }
        if(nearest_1)
        {
            nearest_1 = true;
        }
        else
        {
            nearest_1 = _S258 == u32(7);
        }
        if(nearest_1)
        {
            nearest_1 = true;
        }
        else
        {
            nearest_1 = _S258 == u32(8);
        }
        var _S259 : bool = _S258 == u32(3);
        var _S260 : bool;
        if(_S259)
        {
            _S260 = true;
        }
        else
        {
            _S260 = _S258 == u32(4);
        }
        if(_S260)
        {
            _S260 = true;
        }
        else
        {
            _S260 = _S258 == u32(6);
        }
        if(_S260)
        {
            _S260 = true;
        }
        else
        {
            _S260 = _S258 == u32(7);
        }
        var _S261 : u32 = T_0.t_0.data_5[slot_15].levels_0 - u32(1);
        if(_S260)
        {
            _S260 = _S261 != u32(0);
        }
        else
        {
            _S260 = false;
        }
        if(_S260)
        {
            var _S262 : f32 = clamp(log2(max(_S256 / f32(taps_1), 1.0f)), 0.0f, f32(_S261));
            if(_S259)
            {
                _S260 = true;
            }
            else
            {
                _S260 = _S258 == u32(6);
            }
            if(_S260)
            {
                var low_1 : u32 = u32(floor(_S262));
                var _S263 : u32 = min(low_1 + u32(1), _S261);
                var _S264 : f32 = _S262 - f32(low_1);
                low_0 = low_1;
                between_0 = _S264;
                high_0 = _S263;
            }
            else
            {
                low_0 = u32(floor(_S262 + 0.5f));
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
    var _S265 : vec2<f32> = select(dy_1, dx_1, (_S252 >= _S255));
    var _S266 : vec4<f32> = vec4<f32>(0.0f);
    var i_6 : i32 = i32(0);
    var r_2 : vec4<f32> = _S266;
    loop
    {
        if((i_6 < taps_0))
        {
        }
        else
        {
            break;
        }
        var _S267 : vec2<f32> = uv_5 + _S265 * vec2<f32>(((f32(i_6) + 0.5f) / f32(taps_0) - 0.5f));
        var c_11 : vec4<f32> = at_3(slot_15, low_0, _S267, nearest_1);
        var c_12 : vec4<f32>;
        if((between_0 > 0.0f))
        {
            var _S268 : vec4<f32> = at_3(slot_15, high_0, _S267, nearest_1);
            c_12 = mix(c_11, _S268, vec4<f32>(between_0));
        }
        else
        {
            c_12 = c_11;
        }
        var r_3 : vec4<f32> = r_2 + c_12;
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
            var _S269 : f32 = previous_0.w;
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
                        al_0 = _S269;
                    }
                }
            }
            r_4 = a1_0 * vec4<f32>(al_0) + a2_0 * vec4<f32>((1.0f - al_0));
        }
    case u32(15):
        {
            var _S270 : f32 = a1_0.w;
            r_4 = vec4<f32>(a1_0.xyz + a2_0.xyz * vec3<f32>(_S270), _S270 * a2_0.w);
        }
    case u32(16):
        {
            var _S271 : f32 = a1_0.w;
            r_4 = vec4<f32>(a1_0.xyz + a2_0.xyz * vec3<f32>((1.0f - _S271)), _S271 * a2_0.w);
        }
    case u32(17):
        {
            var _S272 : f32 = a1_0.w;
            r_4 = vec4<f32>((vec3<f32>(1.0f) - a1_0.xyz) * a2_0.xyz + vec3<f32>(_S272), _S272 * a2_0.w);
        }
    case u32(18):
        {
            var _S273 : vec3<f32> = vec3<f32>(2.0f);
            var _S274 : vec3<f32> = vec3<f32>(1.0f);
            r_4 = vec4<f32>(dot(a1_0.xyz * _S273 - _S274, a2_0.xyz * _S273 - _S274));
        }
    default :
        {
            r_4 = a1_0 * a2_0;
        }
    }
    return clamp(r_4, vec4<f32>(0.0f), vec4<f32>(1.0f));
}

fn applyFog_0( c_13 : vec3<f32>,  posEye_4 : vec3<f32>,  fogDepth_2 : f32) -> vec3<f32>
{
    var _S275 : f32 = I_0.fogRange_0;
    var _S276 : bool;
    if((I_0.fogType_0) == 0.0f)
    {
        _S276 = true;
    }
    else
    {
        _S276 = (_S275 <= 0.0f);
    }
    if(_S276)
    {
        return c_13;
    }
    if((fogDepth_2 >= 0.0f))
    {
        return mix(c_13, I_0.fogColor_0, vec3<f32>(min(fogDepth_2, 1.0f)));
    }
    var _S277 : f32 = length(posEye_4);
    var f_1 : f32;
    if((_S277 < _S275))
    {
        var _S278 : f32 = _S275 - _S277;
        f_1 = select(_S278 / _S275, exp(- _S277 / _S278), (I_0.fogType_0) == 2.0f);
    }
    else
    {
        f_1 = 0.0f;
    }
    return c_13 * vec3<f32>(f_1) + I_0.fogColor_0 * vec3<f32>((1.0f - f_1));
}

fn mapped_0( slot_16 : u32) -> bool
{
    var _S279 : bool;
    if(!classicSurface)
    {
        _S279 = (T_0.t_0.data_5[slot_16].bound_0) != u32(0);
    }
    else
    {
        _S279 = false;
    }
    return _S279;
}

fn wrapOct_0( p_8 : vec2<f32>) -> vec2<f32>
{
    return (vec2<f32>(1.0f) - abs(p_8.yx)) * select(vec2<f32>(-1.0f), vec2<f32>(1.0f), (p_8 >= vec2<f32>(0.0f)));
}

fn decodeOct_0( p_9 : vec2<f32>) -> vec3<f32>
{
    var _S280 : f32 = 1.0f - abs(p_9.x) - abs(p_9.y);
    return normalize(vec3<f32>(select(p_9, wrapOct_0(p_9), (_S280 < 0.0f)), _S280));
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
    var _S281 : Surface_0;
    _S281.N_0 = N_1;
    _S281.V_0 = V_1;
    _S281.base_0 = base_1;
    _S281.ambient_3 = ambient_4;
    _S281.specCol_0 = specCol_1;
    _S281.expo_0 = expo_1;
    _S281.physical_0 = physical_1;
    _S281.NdV_0 = NdV_1;
    _S281.F0_0 = F0_1;
    _S281.diffColor_0 = diffColor_1;
    _S281.alpha2_0 = alpha2_1;
    return _S281;
}

fn spotAngle_0( axis_0 : vec3<f32>,  fromLight_0 : vec3<f32>,  d_0 : f32) -> f32
{
    var _S282 : f32 = length(axis_0);
    var _S283 : f32 = clamp(dot(axis_0 / vec3<f32>(select(1.0f, _S282, (_S282 > 9.999999960041972e-13f))), fromLight_0) / d_0, -1.0f, 1.0f);
    return atan2(sqrt((1.0f - _S283) * (1.0f + _S283)), _S283);
}

fn resolveLight_0( L_0 : ptr<function, Light_std430_0>,  posEye_5 : vec3<f32>,  Lout_0 : ptr<function, vec3<f32>>,  att_0 : ptr<function, f32>) -> bool
{
    (*att_0) = 0.0f;
    var _S284 : f32 = (*L_0).kind_1;
    if(((*L_0).kind_1) == 0.0f)
    {
        (*Lout_0) = select(vec3<f32>(0.0f), normalize(- (*L_0).dir_0), ((length((*L_0).dir_0)) > 9.999999960041972e-13f));
        (*att_0) = 1.0f;
        return true;
    }
    var _S285 : vec3<f32> = (*L_0).pos_0 - posEye_5;
    var _S286 : f32 = length(_S285);
    (*Lout_0) = select(vec3<f32>(0.0f, 0.0f, 1.0f), _S285 * vec3<f32>((1.0f / _S286)), (_S286 > 9.99999997475242708e-07f));
    var _S287 : mat3x3<f32> = mat3x3<f32>((*L_0).eyeToFalloff_0.data_6[i32(0)][i32(0)], (*L_0).eyeToFalloff_0.data_6[i32(0)][i32(1)], (*L_0).eyeToFalloff_0.data_6[i32(0)][i32(2)], (*L_0).eyeToFalloff_0.data_6[i32(1)][i32(0)], (*L_0).eyeToFalloff_0.data_6[i32(1)][i32(1)], (*L_0).eyeToFalloff_0.data_6[i32(1)][i32(2)], (*L_0).eyeToFalloff_0.data_6[i32(2)][i32(0)], (*L_0).eyeToFalloff_0.data_6[i32(2)][i32(1)], (*L_0).eyeToFalloff_0.data_6[i32(2)][i32(2)]);
    var _S288 : vec3<f32> = (((_S287) * (- _S285)));
    var _S289 : f32 = length(_S288);
    if((_S289 > ((*L_0).radius_0)))
    {
        return false;
    }
    (*att_0) = 1.0f / max((*L_0).atten_0.x + (*L_0).atten_0.y * _S289 + (*L_0).atten_0.z * _S289 * _S289, 1.0f);
    var _S290 : bool;
    if(_S284 == 2.0f)
    {
        _S290 = (_S289 > 0.0f);
    }
    else
    {
        _S290 = false;
    }
    if(_S290)
    {
        var _S291 : f32 = spotAngle_0((((_S287) * ((*L_0).dir_0))), _S288, _S289);
        var _S292 : f32 = (*L_0).cutoff_0;
        if((_S291 >= ((*L_0).cutoff_0)))
        {
            return false;
        }
        var _S293 : f32 = (*L_0).beam_0;
        if((_S291 > ((*L_0).beam_0)))
        {
            _S290 = (_S292 > _S293);
        }
        else
        {
            _S290 = false;
        }
        if(_S290)
        {
            (*att_0) = (*att_0) * ((_S292 - _S291) / (_S292 - _S293));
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
        var _S294 : mat4x4<f32> = mat4x4<f32>(F_0.shadowClip_0.data_4[i_7].data_1[i32(0)][i32(0)], F_0.shadowClip_0.data_4[i_7].data_1[i32(0)][i32(1)], F_0.shadowClip_0.data_4[i_7].data_1[i32(0)][i32(2)], F_0.shadowClip_0.data_4[i_7].data_1[i32(0)][i32(3)], F_0.shadowClip_0.data_4[i_7].data_1[i32(1)][i32(0)], F_0.shadowClip_0.data_4[i_7].data_1[i32(1)][i32(1)], F_0.shadowClip_0.data_4[i_7].data_1[i32(1)][i32(2)], F_0.shadowClip_0.data_4[i_7].data_1[i32(1)][i32(3)], F_0.shadowClip_0.data_4[i_7].data_1[i32(2)][i32(0)], F_0.shadowClip_0.data_4[i_7].data_1[i32(2)][i32(1)], F_0.shadowClip_0.data_4[i_7].data_1[i32(2)][i32(2)], F_0.shadowClip_0.data_4[i_7].data_1[i32(2)][i32(3)], F_0.shadowClip_0.data_4[i_7].data_1[i32(3)][i32(0)], F_0.shadowClip_0.data_4[i_7].data_1[i32(3)][i32(1)], F_0.shadowClip_0.data_4[i_7].data_1[i32(3)][i32(2)], F_0.shadowClip_0.data_4[i_7].data_1[i32(3)][i32(3)]);
        var c_14 : vec4<f32> = (((_S294) * (vec4<f32>(posEye_6, 1.0f))));
        var _S295 : f32 = c_14.w;
        var _S296 : bool;
        if((_S295 > 0.0f))
        {
            _S296 = (all((((abs(c_14.xy)) <= (c_14.ww)))));
        }
        else
        {
            _S296 = false;
        }
        var _S297 : bool;
        if(_S296)
        {
            _S297 = ((c_14.z) >= 0.0f);
        }
        else
        {
            _S297 = false;
        }
        var _S298 : bool;
        if(_S297)
        {
            _S298 = ((c_14.z) <= _S295);
        }
        else
        {
            _S298 = false;
        }
        if(!_S298)
        {
            i_7 = i_7 + u32(1);
            continue;
        }
        var _S299 : f32 = 2.0f * _S295 / (1024.0f * length(vec3<f32>(_S294[i32(0)].x, _S294[i32(1)].x, _S294[i32(2)].x)));
        var _S300 : f32 = length(normalEye_4);
        if((_S300 > 0.5f))
        {
            _S296 = (_S300 < 2.0f);
        }
        else
        {
            _S296 = false;
        }
        var c_15 : vec4<f32>;
        if(_S296)
        {
            var c_16 : vec4<f32> = (((_S294) * (vec4<f32>(posEye_6 + normalEye_4 * vec3<f32>(_S299), 1.0f))));
            if(!((c_16.w) > 0.0f))
            {
                return 1.0f;
            }
            c_15 = c_16;
        }
        else
        {
            c_15 = c_14;
        }
        var _S301 : f32 = c_15.w;
        var _S302 : vec2<i32> = vec2<i32>(i32(0));
        var _S303 : vec2<i32> = vec2<i32>(i32(1023));
        var _S304 : vec2<i32> = clamp(vec2<i32>(floor((vec2<f32>(0.5f) + vec2<f32>(0.5f, -0.5f) * (c_15.xy / vec2<f32>(_S301))) * vec2<f32>(1024.0f))), _S302, _S303);
        var _S305 : f32 = c_15.z / _S301 - 9.5367431640625e-07f;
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
                var _S306 : vec4<i32> = vec4<i32>(clamp(_S304 + vec2<i32>(dx_2, dy_2), _S302, _S303), i32(i_7), i32(0));
                if((_S305 > (textureLoad((shadowDepth_0), ((_S306)).xy, i32(((_S306)).z), ((_S306)).w))))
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
        var _S307 : f32 = max(dot(S_0.N_0, L_1), 0.0f);
        var _S308 : bool;
        if((_S307 <= 0.0f))
        {
            _S308 = true;
        }
        else
        {
            _S308 = ((S_0.NdV_0) <= 0.0f);
        }
        if(_S308)
        {
            return r_5;
        }
        var _S309 : vec3<f32> = L_1 + S_0.V_0;
        var _S310 : f32 = length(_S309);
        var _S311 : vec3<f32> = select(vec3<f32>(0.0f), _S309 / vec3<f32>(_S310), (_S310 > 9.999999960041972e-13f));
        var _S312 : f32 = max(dot(S_0.N_0, _S311), 0.0f);
        var _S313 : f32 = _S312 * _S312 * (S_0.alpha2_0 - 1.0f) + 1.0f;
        var _S314 : f32 = S_0.NdV_0;
        var _S315 : f32 = 1.0f - S_0.alpha2_0;
        var _S316 : f32 = 1.0f - max(dot(S_0.V_0, _S311), 0.0f);
        var _S317 : f32 = _S316 * _S316 * _S316 * _S316 * _S316;
        return r_5 + (S_0.diffColor_0 * vec3<f32>((0.95999997854232788f * (1.0f - _S317) / 3.1415927410125732f)) + vec3<f32>((S_0.alpha2_0 / (3.1415927410125732f * _S313 * _S313) * (0.5f / max(_S307 * sqrt(_S314 * _S314 * _S315 + S_0.alpha2_0) + S_0.NdV_0 * sqrt(_S307 * _S307 * _S315 + S_0.alpha2_0), 9.9999997473787516e-06f)))) * (S_0.F0_0 + (vec3<f32>(1.0f) - S_0.F0_0) * vec3<f32>(_S317))) * direct_1 * vec3<f32>(_S307);
    }
    var _S318 : vec3<f32> = L_1 + S_0.V_0;
    var _S319 : f32 = length(_S318);
    return S_0.ambient_3 * amb_0 + S_0.base_0 * direct_1 * vec3<f32>(max(dot(S_0.N_0, L_1), 0.0f)) + S_0.specCol_0 * direct_1 * vec3<f32>(select(1.0f, pow(select(0.0f, max(dot(S_0.N_0, _S318) / _S319, 0.0f), (_S319 > 9.99999997475242708e-07f)), S_0.expo_0), ((S_0.expo_0) > 0.0f)));
}

fn shBasis_0( d_1 : vec3<f32>,  _S320 : ptr<function, array<f32, i32(9)>>)
{
    var _S321 : f32 = d_1.y;
    var _S322 : f32 = 0.48860299587249756f * _S321;
    var _S323 : f32 = d_1.z;
    var _S324 : f32 = 0.48860299587249756f * _S323;
    var _S325 : f32 = d_1.x;
    var _S326 : f32 = 0.48860299587249756f * _S325;
    var _S327 : f32 = 1.0925480127334595f * _S325;
    var _S328 : f32 = _S327 * _S321;
    var _S329 : f32 = 1.0925480127334595f * _S321 * _S323;
    var _S330 : f32 = 0.31539198756217957f * (3.0f * _S323 * _S323 - 1.0f);
    var _S331 : f32 = _S327 * _S323;
    var _S332 : f32 = 0.54627400636672974f * (_S325 * _S325 - _S321 * _S321);
    (*_S320)[i32(0)] = 0.28209498524665833f;
    (*_S320)[i32(1)] = _S322;
    (*_S320)[i32(2)] = _S324;
    (*_S320)[i32(3)] = _S326;
    (*_S320)[i32(4)] = _S328;
    (*_S320)[i32(5)] = _S329;
    (*_S320)[i32(6)] = _S330;
    (*_S320)[i32(7)] = _S331;
    (*_S320)[i32(8)] = _S332;
    return;
}

fn irradiance_0( i_8 : u32,  direction_0 : vec3<f32>) -> vec3<f32>
{
    var _S333 : f32 = length(direction_0);
    var _S334 : vec3<f32> = vec3<f32>(0.0f);
    var _S335 : array<f32, i32(9)>;
    shBasis_0(select(_S334, direction_0 / vec3<f32>(_S333), (_S333 > 9.999999960041972e-13f)), &(_S335));
    var _S336 : array<f32, i32(9)> = _S335;
    var k_3 : u32 = u32(0);
    var e_0 : vec3<f32> = _S334;
    loop
    {
        if((k_3 < u32(9)))
        {
        }
        else
        {
            break;
        }
        var e_1 : vec3<f32> = e_0 + environment_0[i_8].sh_0[k_3].xyz * vec3<f32>(_S336[k_3]);
        k_3 = k_3 + u32(1);
        e_0 = e_1;
    }
    return max(e_0, _S334);
}

fn envTexel_0( p_10 : vec2<i32>,  layer_2 : i32,  physical_2 : bool) -> vec3<f32>
{
    var _S337 : vec4<i32> = vec4<i32>(p_10, layer_2, i32(0));
    var _S338 : vec4<f32> = (textureLoad((specularAtlas_0), ((_S337)).xy, i32(((_S337)).z), ((_S337)).w));
    return select(_S338.xyz, decode_0(_S338).xyz, physical_2);
}

fn envSpecular_0( i_9 : u32,  direction_1 : vec3<f32>,  physical_3 : bool) -> vec3<f32>
{
    if((all((direction_1 == vec3<f32>(0.0f)))))
    {
        return vec3<f32>(1.0f);
    }
    var _S339 : CubeLookup_0 = cubeFaceUv_0(direction_1);
    var _S340 : vec2<i32> = vec2<i32>(environment_0[i_9].faceSize_0[_S339.face_0]);
    if((_S340.x) == i32(0))
    {
        return vec3<f32>(1.0f);
    }
    var _S341 : vec2<f32> = vec2<f32>(_S340);
    var _S342 : vec2<f32> = vec2<f32>(0.5f) / _S341;
    var _S343 : vec2<f32> = vec2<f32>(0.5f);
    var _S344 : vec2<f32> = clamp(_S339.uv_0, _S342, vec2<f32>(1.0f) - _S342) * _S341 - _S343;
    var _S345 : vec2<i32> = vec2<i32>(i32(0), i32(environment_0[i_9].region_1.x));
    var _S346 : i32 = i32(environment_0[i_9].region_1.y + _S339.face_0);
    if((((environment_0[i_9].nearestMask_0) & (((u32(1) << ((_S339.face_0))))))) != u32(0))
    {
        return envTexel_0(vec2<i32>(floor(_S344 + _S343)) + _S345, _S346, physical_3);
    }
    var _S347 : vec2<i32> = vec2<i32>(floor(_S344));
    var _S348 : vec2<i32> = max(_S347, vec2<i32>(i32(0))) + _S345;
    var _S349 : vec2<i32> = vec2<i32>(i32(1));
    var _S350 : vec2<i32> = min(_S347 + _S349, _S340 - _S349) + _S345;
    var _S351 : vec2<f32> = fract(_S344);
    var _S352 : vec3<f32> = envTexel_0(_S348, _S346, physical_3);
    var _S353 : vec3<f32> = envTexel_0(vec2<i32>(_S348.x, _S350.y), _S346, physical_3);
    var _S354 : vec3<f32> = vec3<f32>(_S351.x);
    var _S355 : vec3<f32> = _S352 + (envTexel_0(vec2<i32>(_S350.x, _S348.y), _S346, physical_3) - _S352) * _S354;
    return _S355 + (_S353 + (envTexel_0(_S350, _S346, physical_3) - _S353) * _S354 - _S355) * vec3<f32>(_S351.y);
}

fn envBRDF_0( F0_2 : vec3<f32>,  roughness_1 : f32,  NdV_2 : f32) -> vec3<f32>
{
    var _S356 : vec4<f32> = vec4<f32>(-1.0f, -0.027499999850988388f, -0.57200002670288086f, 0.02199999988079071f) * vec4<f32>(roughness_1) + vec4<f32>(1.0f, 0.042500000447034836f, 1.0399999618530273f, -0.039999999105930328f);
    var _S357 : f32 = _S356.x;
    var _S358 : f32 = min(_S357 * _S357, exp2(-9.2799997329711914f * NdV_2)) * _S357 + _S356.y;
    return F0_2 * vec3<f32>((-1.0399999618530273f * _S358 + _S356.z)) + vec3<f32>((1.0399999618530273f * _S358 + _S356.w));
}

fn linearToSrgbUnbounded_0( c_17 : vec3<f32>) -> vec3<f32>
{
    return select(vec3<f32>(1.0549999475479126f) * pow(c_17, vec3<f32>(0.4166666567325592f)) - vec3<f32>(0.054999999701976776f), c_17 * vec3<f32>(12.920000076293945f), (c_17 < vec3<f32>(0.0031308000907301903f)));
}

fn environmentTerm_0( i_10 : u32,  S_1 : Surface_0,  roughness_2 : f32,  N_2 : vec3<f32>,  R_0 : vec3<f32>) -> vec3<f32>
{
    var _S359 : mat3x3<f32> = transpose(mat3x3<f32>(environment_0[i_10].environmentToWorld_0.data_6[i32(0)][i32(0)], environment_0[i_10].environmentToWorld_0.data_6[i32(0)][i32(1)], environment_0[i_10].environmentToWorld_0.data_6[i32(0)][i32(2)], environment_0[i_10].environmentToWorld_0.data_6[i32(1)][i32(0)], environment_0[i_10].environmentToWorld_0.data_6[i32(1)][i32(1)], environment_0[i_10].environmentToWorld_0.data_6[i32(1)][i32(2)], environment_0[i_10].environmentToWorld_0.data_6[i32(2)][i32(0)], environment_0[i_10].environmentToWorld_0.data_6[i32(2)][i32(1)], environment_0[i_10].environmentToWorld_0.data_6[i32(2)][i32(2)]));
    var _S360 : vec3<f32> = (((_S359) * (R_0)));
    var _S361 : bool = (environment_0[i_10].diffuseWorld_0) != u32(0);
    var _S362 : vec3<f32> = irradiance_0(i_10, select((((_S359) * (N_2))), N_2, _S361));
    var _S363 : bool = (environment_0[i_10].hasSpecular_0) != u32(0);
    var _S364 : vec3<f32> = vec3<f32>(0.0f);
    var specular_1 : vec3<f32>;
    if(_S363)
    {
        specular_1 = envSpecular_0(i_10, select(_S360, R_0, (environment_0[i_10].specularWorld_0) != u32(0)), S_1.physical_0);
    }
    else
    {
        specular_1 = _S364;
    }
    var _S365 : vec3<f32> = environment_0[i_10].direct_0;
    var _S366 : vec3<f32> = environment_0[i_10].ambient_2;
    if(S_1.physical_0)
    {
        var radiance_0 : vec3<f32> = irradiance_0(i_10, select(_S360, R_0, _S361));
        var radiance_1 : vec3<f32>;
        if(_S363)
        {
            radiance_1 = specular_1 + (radiance_0 - specular_1) * vec3<f32>(roughness_2);
        }
        else
        {
            radiance_1 = radiance_0;
        }
        return S_1.diffColor_0 * _S366 + (S_1.diffColor_0 * vec3<f32>((1.0f - envBRDF_0(vec3<f32>(0.039999999105930328f), roughness_2, S_1.NdV_0).x)) * _S362 + radiance_1 * envBRDF_0(S_1.F0_0, roughness_2, S_1.NdV_0)) * _S365;
    }
    return S_1.ambient_3 * _S366 + S_1.base_0 * linearToSrgbUnbounded_0(_S362) * _S365 + S_1.specCol_0 * specular_1 * _S365;
}

fn linearToSrgb_0( c_18 : vec3<f32>) -> vec3<f32>
{
    return select(vec3<f32>(1.0549999475479126f) * pow(clamp(c_18, vec3<f32>(0.0f), vec3<f32>(1.0f)), vec3<f32>(0.4166666567325592f)) - vec3<f32>(0.054999999701976776f), c_18 * vec3<f32>(12.920000076293945f), (c_18 < vec3<f32>(0.0031308000907301903f)));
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

fn projTexel_0( _S367 : u32,  _S368 : i32,  _S369 : i32) -> vec4<f32>
{
    var _S370 : vec4<f32> = F_0.projectors_0.data_2[_S367].region_0;
    var _S371 : vec2<i32> = vec2<i32>(F_0.projectors_0.data_2[_S367].region_0.yz);
    var _S372 : vec2<u32> = F_0.projectors_0.data_2[_S367].wrap_0;
    var _S373 : i32 = wrapIndex_0(_S368, _S371.x, F_0.projectors_0.data_2[_S367].wrap_0.x);
    var _S374 : i32 = wrapIndex_0(_S369, _S371.y, _S372.y);
    var _S375 : bool;
    if((_S373 < i32(0)))
    {
        _S375 = true;
    }
    else
    {
        _S375 = (_S374 < i32(0));
    }
    if(_S375)
    {
        return F_0.projectors_0.data_2[_S367].border_0;
    }
    var _S376 : vec3<i32> = vec3<i32>(vec2<i32>(_S373, _S374 + i32(_S370.x)), i32(0));
    return (textureLoad((projectorAtlas_0), ((_S376)).xy, ((_S376)).z));
}

fn projected_0( _S377 : u32,  _S378 : vec3<f32>,  _S379 : ptr<function, vec3<f32>>) -> bool
{
    var _S380 : vec4<f32> = (((mat4x4<f32>(F_0.projectors_0.data_2[_S377].view_0.data_1[i32(0)][i32(0)], F_0.projectors_0.data_2[_S377].view_0.data_1[i32(0)][i32(1)], F_0.projectors_0.data_2[_S377].view_0.data_1[i32(0)][i32(2)], F_0.projectors_0.data_2[_S377].view_0.data_1[i32(0)][i32(3)], F_0.projectors_0.data_2[_S377].view_0.data_1[i32(1)][i32(0)], F_0.projectors_0.data_2[_S377].view_0.data_1[i32(1)][i32(1)], F_0.projectors_0.data_2[_S377].view_0.data_1[i32(1)][i32(2)], F_0.projectors_0.data_2[_S377].view_0.data_1[i32(1)][i32(3)], F_0.projectors_0.data_2[_S377].view_0.data_1[i32(2)][i32(0)], F_0.projectors_0.data_2[_S377].view_0.data_1[i32(2)][i32(1)], F_0.projectors_0.data_2[_S377].view_0.data_1[i32(2)][i32(2)], F_0.projectors_0.data_2[_S377].view_0.data_1[i32(2)][i32(3)], F_0.projectors_0.data_2[_S377].view_0.data_1[i32(3)][i32(0)], F_0.projectors_0.data_2[_S377].view_0.data_1[i32(3)][i32(1)], F_0.projectors_0.data_2[_S377].view_0.data_1[i32(3)][i32(2)], F_0.projectors_0.data_2[_S377].view_0.data_1[i32(3)][i32(3)])) * (vec4<f32>(_S378, 1.0f))));
    var _S381 : f32 = - _S380.z;
    if(select((_S381 <= 0.0f), (_S381 < 0.0f), (F_0.projectors_0.data_2[_S377].parallel_0) != u32(0)))
    {
        return false;
    }
    var _S382 : f32 = F_0.projectors_0.data_2[_S377].near_0;
    var _S383 : bool;
    if(((F_0.projectors_0.data_2[_S377].near_0) > 0.0f))
    {
        _S383 = (_S381 < _S382);
    }
    else
    {
        _S383 = false;
    }
    if(_S383)
    {
        return false;
    }
    var _S384 : f32 = F_0.projectors_0.data_2[_S377].far_0;
    if(((F_0.projectors_0.data_2[_S377].far_0) > 0.0f))
    {
        _S383 = (_S381 > _S384);
    }
    else
    {
        _S383 = false;
    }
    if(_S383)
    {
        return false;
    }
    var _S385 : vec4<f32> = (((mat4x4<f32>(F_0.projectors_0.data_2[_S377].proj_0.data_1[i32(0)][i32(0)], F_0.projectors_0.data_2[_S377].proj_0.data_1[i32(0)][i32(1)], F_0.projectors_0.data_2[_S377].proj_0.data_1[i32(0)][i32(2)], F_0.projectors_0.data_2[_S377].proj_0.data_1[i32(0)][i32(3)], F_0.projectors_0.data_2[_S377].proj_0.data_1[i32(1)][i32(0)], F_0.projectors_0.data_2[_S377].proj_0.data_1[i32(1)][i32(1)], F_0.projectors_0.data_2[_S377].proj_0.data_1[i32(1)][i32(2)], F_0.projectors_0.data_2[_S377].proj_0.data_1[i32(1)][i32(3)], F_0.projectors_0.data_2[_S377].proj_0.data_1[i32(2)][i32(0)], F_0.projectors_0.data_2[_S377].proj_0.data_1[i32(2)][i32(1)], F_0.projectors_0.data_2[_S377].proj_0.data_1[i32(2)][i32(2)], F_0.projectors_0.data_2[_S377].proj_0.data_1[i32(2)][i32(3)], F_0.projectors_0.data_2[_S377].proj_0.data_1[i32(3)][i32(0)], F_0.projectors_0.data_2[_S377].proj_0.data_1[i32(3)][i32(1)], F_0.projectors_0.data_2[_S377].proj_0.data_1[i32(3)][i32(2)], F_0.projectors_0.data_2[_S377].proj_0.data_1[i32(3)][i32(3)])) * (_S380)));
    var _S386 : f32 = _S385.w;
    if((_S386 <= 0.0f))
    {
        _S383 = true;
    }
    else
    {
        _S383 = ((_S385.x) < (- _S386));
    }
    if(_S383)
    {
        _S383 = true;
    }
    else
    {
        _S383 = ((_S385.x) > _S386);
    }
    if(_S383)
    {
        _S383 = true;
    }
    else
    {
        _S383 = ((_S385.y) < (- _S386));
    }
    if(_S383)
    {
        _S383 = true;
    }
    else
    {
        _S383 = ((_S385.y) > _S386);
    }
    if(_S383)
    {
        return false;
    }
    var _S387 : vec4<f32> = F_0.projectors_0.data_2[_S377].region_0;
    if((F_0.projectors_0.data_2[_S377].region_0.w) == 0.0f)
    {
        (*_S379) = vec3<f32>(1.0f);
        return true;
    }
    var _S388 : vec2<f32> = _S385.xy / vec2<f32>(_S386) * vec2<f32>(0.5f) + vec2<f32>(0.5f);
    var _S389 : vec2<i32> = vec2<i32>(_S387.yz);
    var _S390 : u32 = F_0.projectors_0.data_2[_S377].wrap_0.x;
    var _S391 : i32 = _S389.x;
    var _S392 : f32 = wrapf_0(_S388.x, _S390, _S391) * f32(_S391) - 0.5f;
    var _S393 : u32 = F_0.projectors_0.data_2[_S377].wrap_0.y;
    var _S394 : i32 = _S389.y;
    var _S395 : f32 = wrapf_0(_S388.y, _S393, _S394) * f32(_S394) - 0.5f;
    var _S396 : u32 = F_0.projectors_0.data_2[_S377].mag_0;
    if((F_0.projectors_0.data_2[_S377].mag_0) == u32(3))
    {
        _S383 = true;
    }
    else
    {
        _S383 = _S396 == u32(4);
    }
    var t_4 : vec4<f32>;
    if(_S383)
    {
        var ix_2 : i32 = i32(floor(_S392 + 0.5f));
        var iy_2 : i32 = i32(floor(_S395 + 0.5f));
        if(_S390 == u32(2))
        {
            _S383 = (ix_2 >= _S391);
        }
        else
        {
            _S383 = false;
        }
        var ix_3 : i32;
        if(_S383)
        {
            ix_3 = _S391 - i32(1);
        }
        else
        {
            ix_3 = ix_2;
        }
        if(_S393 == u32(2))
        {
            _S383 = (iy_2 >= _S394);
        }
        else
        {
            _S383 = false;
        }
        var iy_3 : i32;
        if(_S383)
        {
            iy_3 = _S394 - i32(1);
        }
        else
        {
            iy_3 = iy_2;
        }
        var _S397 : vec4<f32> = projTexel_0(_S377, ix_3, iy_3);
        t_4 = _S397;
    }
    else
    {
        var _S398 : i32 = i32(floor(_S392));
        var _S399 : i32 = i32(floor(_S395));
        var _S400 : f32 = _S392 - f32(_S398);
        var _S401 : f32 = _S395 - f32(_S399);
        var _S402 : vec4<f32> = projTexel_0(_S377, _S398, _S399);
        var _S403 : i32 = _S398 + i32(1);
        var _S404 : vec4<f32> = projTexel_0(_S377, _S403, _S399);
        var _S405 : vec4<f32> = vec4<f32>(_S400);
        var _S406 : vec4<f32> = mix(_S402, _S404, _S405);
        var _S407 : i32 = _S399 + i32(1);
        var _S408 : vec4<f32> = projTexel_0(_S377, _S398, _S407);
        var _S409 : vec4<f32> = projTexel_0(_S377, _S403, _S407);
        t_4 = mix(_S406, mix(_S408, _S409, _S405), vec4<f32>(_S401));
    }
    (*_S379) = t_4.xyz * vec3<f32>(t_4.w);
    return true;
}

fn elements_0() -> u32
{
    var _S410 : vec2<u32> = vec2<u32>(arrayLength(&projectorNodes_0), 48);
    return _S410.x;
}

fn projectorVisibility_0( _S411 : u32,  _S412 : vec3<f32>,  _S413 : vec3<f32>,  _S414 : f32) -> f32
{
    var _S415 : vec3<f32> = _S412 * vec3<f32>(F_0.projectors_0.data_2[_S411].inverseScale_0) + _S413 * vec3<f32>(9.9999997473787516e-06f);
    var _S416 : f32 = _S414 * F_0.projectors_0.data_2[_S411].inverseScale_0 - 9.9999997473787516e-06f;
    var _S417 : vec3<f32> = vec3<f32>(9.99999968265522539e-21f);
    var _S418 : vec3<f32> = vec3<f32>(1.0f) / select(_S413, _S417, ((abs(_S413)) < _S417));
    var _S419 : u32 = elements_0();
    var i_11 : u32 = u32(0);
    loop
    {
        if((i_11 < _S419))
        {
        }
        else
        {
            break;
        }
        var _S420 : ProjectorNode_std430_0 = projectorNodes_0[i_11];
        var _S421 : u32 = i_11 + u32(1);
        var _S422 : bool;
        var _S423 : bool;
        if((_S420.skip_0) != u32(0))
        {
            var _S424 : vec3<f32> = (_S420.a_0 - _S415) * _S418;
            var _S425 : vec3<f32> = (_S420.b_0 - _S415) * _S418;
            var _S426 : vec3<f32> = min(_S424, _S425);
            var _S427 : vec3<f32> = max(_S424, _S425);
            var _S428 : f32 = max(max(_S426.x, _S426.y), _S426.z);
            var _S429 : f32 = min(min(_S427.x, _S427.y), _S427.z);
            if((_S428 <= _S429))
            {
                _S422 = (_S429 >= 0.0f);
            }
            else
            {
                _S422 = false;
            }
            if(_S422)
            {
                if((F_0.projectors_0.data_2[_S411].parallel_0) != u32(0))
                {
                    _S423 = true;
                }
                else
                {
                    _S423 = (_S428 <= _S416);
                }
            }
            else
            {
                _S423 = false;
            }
            var i_12 : u32;
            if(!_S423)
            {
                i_12 = _S420.skip_0;
            }
            else
            {
                i_12 = _S421;
            }
            i_11 = i_12;
            continue;
        }
        var _S430 : vec3<f32> = _S420.b_0 - _S420.a_0;
        var _S431 : vec3<f32> = _S420.c_0 - _S420.a_0;
        var _S432 : vec3<f32> = cross(_S413, _S431);
        var _S433 : f32 = dot(_S430, _S432);
        if(((abs(_S433)) <= (8.88178419700125232e-16f * dot(abs(_S430), abs(_S432)))))
        {
            i_11 = _S421;
            continue;
        }
        var _S434 : vec3<f32> = _S415 - _S420.a_0;
        var _S435 : vec3<f32> = cross(_S434, _S430);
        var _S436 : f32 = dot(_S434, _S432) / _S433;
        var _S437 : f32 = dot(_S413, _S435) / _S433;
        var _S438 : f32 = dot(_S431, _S435) / _S433;
        if((_S436 >= 0.0f))
        {
            _S422 = (_S437 >= 0.0f);
        }
        else
        {
            _S422 = false;
        }
        if(_S422)
        {
            _S423 = ((_S436 + _S437) <= 1.0f);
        }
        else
        {
            _S423 = false;
        }
        var _S439 : bool;
        if(_S423)
        {
            _S439 = (_S438 > 9.9999997473787516e-06f);
        }
        else
        {
            _S439 = false;
        }
        var _S440 : bool;
        if(_S439)
        {
            if((F_0.projectors_0.data_2[_S411].parallel_0) != u32(0))
            {
                _S440 = true;
            }
            else
            {
                _S440 = (_S438 < _S416);
            }
        }
        else
        {
            _S440 = false;
        }
        if(_S440)
        {
            return 1.0f - F_0.projectors_0.data_2[_S411].shadowIntensity_0;
        }
        i_11 = _S421;
    }
    return 1.0f;
}

fn surfaceColor_0( v_3 : VOut_0,  front_2 : bool,  sprite_0 : bool) -> vec4<f32>
{
    var _S441 : bool;
    var _S442 : bool;
    var d_2 : vec3<f32>;
    var i_13 : u32;
    var _S443 : VOut_0 = v_3;
    var _S444 : bool;
    if(shadowPass)
    {
        _S444 = (I_0.alphaMode_0) != u32(2);
    }
    else
    {
        _S444 = false;
    }
    if(_S444)
    {
        return vec4<f32>(0.0f);
    }
    if((((I_0.coords3_0) & (u32(32)))) != u32(0))
    {
        var _S445 : vec4<f32> = select(vec4<f32>(1.0f), _S443.weights_0, (_S443.weights_0) != vec4<f32>(0.0f));
        _S443.uv01_0 = _S443.uv01_0 / _S445.xxyy;
        _S443.uv23_0 = _S443.uv23_0 / _S445.zzww;
        var _S446 : vec3<f32> = _S443.tc3aFog_0.xyz / vec3<f32>(_S445.x);
        _S443.tc3aFog_0.x = _S446.x;
        _S443.tc3aFog_0.y = _S446.y;
        _S443.tc3aFog_0.z = _S446.z;
        _S443.tc3b_0 = _S443.tc3b_0 / vec3<f32>(_S445.y);
        _S443.tc3c_0 = _S443.tc3c_0 / vec3<f32>(_S445.z);
        _S443.tc3d_0 = _S443.tc3d_0 / vec3<f32>(_S445.w);
    }
    var _S447 : vec4<f32> = dpdxFine(_S443.uv01_0);
    var _S448 : vec4<f32> = dpdyFine(_S443.uv01_0);
    var _S449 : vec4<f32> = dpdxFine(_S443.uv23_0);
    var _S450 : vec4<f32> = dpdyFine(_S443.uv23_0);
    var _S451 : vec3<f32> = dpdxFine(_S443.posEye_0);
    var _S452 : vec3<f32> = dpdyFine(_S443.posEye_0);
    var _S453 : vec2<f32> = _S443.uv01_0.zw;
    var _S454 : vec2<f32> = _S443.uv23_0.xy;
    var _S455 : vec2<f32> = _S443.uv23_0.zw;
    var uvs_0 : array<vec2<f32>, i32(4)>;
    uvs_0[i32(0)] = _S443.uv01_0.xy;
    uvs_0[i32(1)] = _S453;
    uvs_0[i32(2)] = _S454;
    uvs_0[i32(3)] = _S455;
    var _S456 : vec2<f32> = _S447.zw;
    var _S457 : vec2<f32> = _S449.xy;
    var _S458 : vec2<f32> = _S449.zw;
    var dxs_0 : array<vec2<f32>, i32(4)>;
    dxs_0[i32(0)] = _S447.xy;
    dxs_0[i32(1)] = _S456;
    dxs_0[i32(2)] = _S457;
    dxs_0[i32(3)] = _S458;
    var _S459 : vec2<f32> = _S448.zw;
    var _S460 : vec2<f32> = _S450.xy;
    var _S461 : vec2<f32> = _S450.zw;
    var dys_0 : array<vec2<f32>, i32(4)>;
    dys_0[i32(0)] = _S448.xy;
    dys_0[i32(1)] = _S459;
    dys_0[i32(2)] = _S460;
    dys_0[i32(3)] = _S461;
    var k_4 : u32;
    if(sprite_0)
    {
        var _S462 : vec2<f32> = vec2<f32>(_S443.clip_1.x, f32(I_0.framebufferHeight_0) - _S443.clip_1.y);
        var _S463 : f32 = _S443.uv01_0.z;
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
            uvs_0[k_4] = (_S462 - _S443.uv01_0.xy) * vec2<f32>(_S463);
            dxs_0[k_4] = vec2<f32>(_S463, 0.0f);
            dys_0[k_4] = vec2<f32>(0.0f, _S463);
            k_4 = k_4 + u32(1);
        }
    }
    var _S464 : vec3<f32> = dpdxFine(_S443.normalEye_0);
    var _S465 : vec3<f32> = dpdyFine(_S443.normalEye_0);
    var _S466 : vec3<f32> = dpdxFine(_S443.posLocal_0);
    var _S467 : vec3<f32> = dpdyFine(_S443.posLocal_0);
    var _S468 : vec3<f32> = dpdxFine(_S443.normalLocal_0);
    var _S469 : vec3<f32> = dpdyFine(_S443.normalLocal_0);
    var _S470 : mat3x3<f32> = transpose(mat3x3<f32>(F_0.view_1.data_1[i32(0)].xyz, F_0.view_1.data_1[i32(1)].xyz, F_0.view_1.data_1[i32(2)].xyz));
    var eyeToWorld_1 : mat3x3<f32>;
    if(shadowPass)
    {
        eyeToWorld_1 = mat3x3<f32>(F_0.eyeToWorld_0.data_3[i32(0)][i32(0)], F_0.eyeToWorld_0.data_3[i32(0)][i32(1)], F_0.eyeToWorld_0.data_3[i32(0)][i32(2)], F_0.eyeToWorld_0.data_3[i32(1)][i32(0)], F_0.eyeToWorld_0.data_3[i32(1)][i32(1)], F_0.eyeToWorld_0.data_3[i32(1)][i32(2)], F_0.eyeToWorld_0.data_3[i32(2)][i32(0)], F_0.eyeToWorld_0.data_3[i32(2)][i32(1)], F_0.eyeToWorld_0.data_3[i32(2)][i32(2)]);
    }
    else
    {
        eyeToWorld_1 = _S470;
    }
    var _S471 : array<vec3<f32>, i32(4)> = array<vec3<f32>, i32(4)>( _S443.tc3aFog_0.xyz, _S443.tc3b_0, _S443.tc3c_0, _S443.tc3d_0 );
    var _S472 : vec4<f32> = vec4<f32>(0.0f);
    var texels_0 : array<vec4<f32>, i32(10)>;
    texels_0[i32(0)] = _S472;
    texels_0[i32(1)] = _S472;
    texels_0[i32(2)] = _S472;
    texels_0[i32(3)] = _S472;
    texels_0[i32(4)] = _S472;
    texels_0[i32(5)] = _S472;
    texels_0[i32(6)] = _S472;
    texels_0[i32(7)] = _S472;
    texels_0[i32(8)] = _S472;
    texels_0[i32(9)] = _S472;
    var _S473 : u32 = min(T_0.t_0.data_5[i32(4)].channel_0, u32(3));
    var duvx_0 : vec2<f32> = dxs_0[_S473];
    var duvy_0 : vec2<f32> = dys_0[_S473];
    k_4 = u32(0);
    loop
    {
        if(!classicSurface)
        {
            _S444 = (k_4 < u32(10));
        }
        else
        {
            _S444 = false;
        }
        if(_S444)
        {
        }
        else
        {
            break;
        }
        var _S474 : u32 = k_4;
        var _S475 : u32 = min(T_0.t_0.data_5[_S474].channel_0, u32(3));
        var _S476 : u32 = T_0.t_0.data_5[_S474].genMode_0;
        var _S477 : bool = (((((I_0.coords3_0) >> (_S475))) & (u32(1)))) != u32(0);
        if(!plainTextures)
        {
            _S441 = (T_0.t_0.data_5[_S474].kind_0) == u32(1);
        }
        else
        {
            _S441 = false;
        }
        var duvx_1 : vec2<f32>;
        var duvy_1 : vec2<f32>;
        if(_S441)
        {
            if(_S476 != u32(0))
            {
                var d_3 : vec3<f32> = genVec_0(_S476, k_4, _S443.posEye_0, _S443.normalEye_0, _S443.posLocal_0, _S443.normalLocal_0, front_2);
                if(eyeSpaceGen_0(_S476))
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
                if(_S477)
                {
                    d_2 = _S471[_S475];
                }
                else
                {
                    d_2 = (((eyeToWorld_1) * (genVec_0(u32(4), k_4, _S443.posEye_0, _S443.normalEye_0, _S443.posLocal_0, _S443.normalLocal_0, front_2))));
                }
            }
            var _S478 : vec4<f32> = (((mat4x4<f32>(T_0.t_0.data_5[_S474].m3d_0.data_1[i32(0)][i32(0)], T_0.t_0.data_5[_S474].m3d_0.data_1[i32(0)][i32(1)], T_0.t_0.data_5[_S474].m3d_0.data_1[i32(0)][i32(2)], T_0.t_0.data_5[_S474].m3d_0.data_1[i32(0)][i32(3)], T_0.t_0.data_5[_S474].m3d_0.data_1[i32(1)][i32(0)], T_0.t_0.data_5[_S474].m3d_0.data_1[i32(1)][i32(1)], T_0.t_0.data_5[_S474].m3d_0.data_1[i32(1)][i32(2)], T_0.t_0.data_5[_S474].m3d_0.data_1[i32(1)][i32(3)], T_0.t_0.data_5[_S474].m3d_0.data_1[i32(2)][i32(0)], T_0.t_0.data_5[_S474].m3d_0.data_1[i32(2)][i32(1)], T_0.t_0.data_5[_S474].m3d_0.data_1[i32(2)][i32(2)], T_0.t_0.data_5[_S474].m3d_0.data_1[i32(2)][i32(3)], T_0.t_0.data_5[_S474].m3d_0.data_1[i32(3)][i32(0)], T_0.t_0.data_5[_S474].m3d_0.data_1[i32(3)][i32(1)], T_0.t_0.data_5[_S474].m3d_0.data_1[i32(3)][i32(2)], T_0.t_0.data_5[_S474].m3d_0.data_1[i32(3)][i32(3)])) * (vec4<f32>(d_2, 1.0f))));
            var _S479 : f32 = _S478.w;
            texels_0[k_4] = sampleCube_0(k_4, _S478.xyz / vec3<f32>(select(1.0f, _S479, _S479 != 0.0f)));
            duvx_1 = duvx_0;
            duvy_1 = duvy_0;
        }
        else
        {
            if(!plainTextures)
            {
                _S442 = (T_0.t_0.data_5[_S474].kind_0) == u32(2);
            }
            else
            {
                _S442 = false;
            }
            var _S480 : bool;
            if(_S442)
            {
                var _S481 : vec3<f32> = vec3<f32>(uvs_0[_S475], 0.0f);
                if(_S477)
                {
                    _S480 = true;
                }
                else
                {
                    _S480 = (I_0.coords3_0) == u32(16);
                }
                if(_S480)
                {
                    d_2 = _S471[_S475];
                }
                else
                {
                    if(_S476 != u32(0))
                    {
                        d_2 = vec3<f32>(genUv_0(k_4, _S443.posEye_0, _S443.normalEye_0, _S443.posLocal_0, _S443.normalLocal_0, front_2), 0.0f);
                    }
                    else
                    {
                        d_2 = _S481;
                    }
                }
                var _S482 : u32 = k_4;
                var _S483 : vec4<f32> = sample3D_0(k_4, d_2);
                texels_0[_S482] = _S483;
                duvx_1 = duvx_0;
                duvy_1 = duvy_0;
            }
            else
            {
                var _S484 : vec2<f32> = uvs_0[_S475];
                var ux_0 : vec2<f32> = dxs_0[_S475];
                var uy_0 : vec2<f32> = dys_0[_S475];
                var uv_6 : vec2<f32>;
                var ux_1 : vec2<f32>;
                var uy_1 : vec2<f32>;
                if(sprite_0)
                {
                    var uv_7 : vec2<f32> = transformUv_0(k_4, uvs_0[_S475]);
                    var _S485 : vec2<f32> = transformUv_0(k_4, uvs_0[_S475] + ux_0) - uv_7;
                    var _S486 : vec2<f32> = transformUv_0(k_4, uvs_0[_S475] + uy_0) - uv_7;
                    uv_6 = uv_7;
                    ux_1 = _S485;
                    uy_1 = _S486;
                }
                else
                {
                    if(!plainTextures)
                    {
                        _S480 = _S476 != u32(0);
                    }
                    else
                    {
                        _S480 = false;
                    }
                    if(_S480)
                    {
                        var uv_8 : vec2<f32> = genUv_0(k_4, _S443.posEye_0, _S443.normalEye_0, _S443.posLocal_0, _S443.normalLocal_0, front_2);
                        var _S487 : vec2<f32> = genUv_0(k_4, _S443.posEye_0 + _S451, _S443.normalEye_0 + _S464, _S443.posLocal_0 + _S466, _S443.normalLocal_0 + _S468, front_2) - uv_8;
                        var _S488 : vec2<f32> = genUv_0(k_4, _S443.posEye_0 + _S452, _S443.normalEye_0 + _S465, _S443.posLocal_0 + _S467, _S443.normalLocal_0 + _S469, front_2) - uv_8;
                        uv_6 = uv_8;
                        ux_1 = _S487;
                        uy_1 = _S488;
                    }
                    else
                    {
                        uv_6 = _S484;
                        ux_1 = ux_0;
                        uy_1 = uy_0;
                    }
                }
                var _S489 : u32 = k_4;
                var _S490 : vec4<f32> = sampleTex_0(k_4, uv_6, ux_1, uy_1);
                texels_0[_S489] = _S490;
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
        var _S491 : u32 = k_4 + u32(1);
        duvx_0 = duvx_1;
        duvy_0 = duvy_1;
        k_4 = _S491;
    }
    var _S492 : vec4<f32> = I_0.material_0.diffuse_0;
    var _S493 : vec3<f32> = I_0.material_0.emissive_0;
    var _S494 : f32 = I_0.material_0.ambientIntensity_0;
    var _S495 : vec3<f32> = I_0.material_0.specular_0;
    var _S496 : f32 = I_0.material_0.shininess_0;
    var _S497 : f32 = I_0.material_0.metallic_0;
    var _S498 : f32 = I_0.material_0.roughness_0;
    var _S499 : f32 = I_0.material_0.normalScale_0;
    var _S500 : f32 = I_0.material_0.occlusionStrength_0;
    var _S501 : bool = !front_2;
    if(_S501)
    {
        _S444 = (I_0.hasBack_0) != u32(0);
    }
    else
    {
        _S444 = false;
    }
    var m_3 : Material_0;
    if(_S444)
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
        m_3.diffuse_0 = _S492;
        m_3.emissive_0 = _S493;
        m_3.ambientIntensity_0 = _S494;
        m_3.specular_0 = _S495;
        m_3.shininess_0 = _S496;
        m_3.metallic_0 = _S497;
        m_3.roughness_0 = _S498;
        m_3.normalScale_0 = _S499;
        m_3.occlusionStrength_0 = _S500;
    }
    var _S502 : bool = (I_0.shading_0) == u32(1);
    if(!classicSurface)
    {
        _S444 = (I_0.shading_0) == u32(2);
    }
    else
    {
        _S444 = false;
    }
    var _S503 : Material_0 = m_3;
    var base_2 : vec3<f32> = select(select(m_3.diffuse_0.xyz, m_3.emissive_0, _S502), _S443.color_2.xyz, (I_0.hasColors_0) != u32(0));
    var _S504 : vec4<f32> = vec4<f32>(base_2, select(m_3.diffuse_0.w, _S443.color_2.w, (I_0.hasColors_0) == u32(2)));
    if(classicSurface)
    {
        _S441 = (T_0.stages_0) != u32(0);
    }
    else
    {
        _S441 = false;
    }
    var acc_0 : vec4<f32>;
    if(_S441)
    {
        var _S505 : vec4<f32> = at_3(u32(0), u32(0), _S443.uv01_0.xy, false);
        acc_0 = clamp(_S505 * _S504, _S472, vec4<f32>(1.0f));
    }
    else
    {
        acc_0 = _S504;
    }
    k_4 = u32(0);
    loop
    {
        if(!classicSurface)
        {
            _S441 = (k_4 < (T_0.stages_0));
        }
        else
        {
            _S441 = false;
        }
        if(_S441)
        {
        }
        else
        {
            break;
        }
        var _S506 : u32 = k_4;
        var _S507 : u32 = T_0.t_0.data_5[_S506].source_0;
        var a2_1 : vec4<f32>;
        if((T_0.t_0.data_5[_S506].source_0) == u32(1))
        {
            a2_1 = vec4<f32>(base_2, _S504.w);
        }
        else
        {
            if(_S507 == u32(2))
            {
                a2_1 = vec4<f32>(select(m_3.specular_0, vec3<f32>(1.0f), (I_0.shading_0) != u32(0)), _S504.w);
            }
            else
            {
                if(_S507 == u32(3))
                {
                    a2_1 = T_0.t_0.data_5[_S506].factor_0;
                }
                else
                {
                    a2_1 = acc_0;
                }
            }
        }
        var _S508 : f32 = _S504.w;
        var _S509 : f32 = T_0.t_0.data_5[_S506].factor_0.w;
        var acc_1 : vec4<f32> = vec4<f32>(combine_0(T_0.t_0.data_5[_S506].modeRGB_0, texels_0[k_4], a2_1, acc_0, _S508, _S509).xyz, combine_0(T_0.t_0.data_5[_S506].modeA_0, texels_0[k_4], a2_1, acc_0, _S508, _S509).w);
        var _S510 : u32 = T_0.t_0.data_5[_S506].func_0;
        if((T_0.t_0.data_5[_S506].func_0) == u32(1))
        {
            acc_0 = vec4<f32>(1.0f) - acc_1;
        }
        else
        {
            var acc_2 : vec4<f32>;
            if(_S510 == u32(2))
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
        _S441 = (I_0.alphaMode_0) == u32(2);
    }
    else
    {
        _S441 = false;
    }
    if(_S441)
    {
        _S441 = (alpha_0 < (I_0.alphaCutoff_0));
    }
    else
    {
        _S441 = false;
    }
    if(_S441)
    {
        discard;
    }
    if(shadowPass)
    {
        return _S472;
    }
    if(_S502)
    {
        return vec4<f32>(clamp(applyFog_0(base_3, _S443.posEye_0, _S443.tc3aFog_0.w), vec3<f32>(0.0f), vec3<f32>(1.0f)), alpha_0);
    }
    var Ngeo_0 : vec3<f32> = normalize(_S443.normalEye_0);
    if(_S501)
    {
        d_2 = - Ngeo_0;
    }
    else
    {
        d_2 = Ngeo_0;
    }
    if((I_0.hasNormals_0) == u32(0))
    {
        d_2 = normalize(cross(_S452, _S451));
    }
    var N_3 : vec3<f32>;
    if(mapped_0(u32(4)))
    {
        var tsN_0 : vec3<f32> = texels_0[i32(4)].xyz * vec3<f32>(2.0f) - vec3<f32>(1.0f);
        var tsN_1 : vec3<f32> = normalize(vec3<f32>(tsN_0.xy * vec2<f32>(m_3.normalScale_0), tsN_0.z));
        var _S511 : f32 = duvx_0.x;
        var _S512 : f32 = duvy_0.y;
        var _S513 : f32 = duvx_0.y;
        var _S514 : f32 = duvy_0.x;
        var _S515 : f32 = _S511 * _S512 - _S513 * _S514;
        if((T_0.t_0.data_5[i32(4)].channel_0) == _S473)
        {
            _S441 = (any(((_S443.frame_0) != vec4<f32>(0.0f))));
        }
        else
        {
            _S441 = false;
        }
        if(_S441)
        {
            if(((_S443.frame_0.x) <= 1.0f))
            {
                var _S516 : vec3<f32> = decodeOct_0(_S443.frame_0.xy);
                var _S517 : vec3<f32> = _S516 - vec3<f32>(dot(_S516, d_2)) * d_2;
                if(((dot(_S517, _S517)) > 0.0f))
                {
                    var _S518 : vec3<f32> = normalize(_S517);
                    N_3 = normalize(_S518 * vec3<f32>(tsN_1.x) + cross(d_2, _S518) * vec3<f32>(f32((i32(sign((dot(d_2, decodeOct_0(_S443.frame_0.zw)))))))) * vec3<f32>(tsN_1.y) + d_2 * vec3<f32>(tsN_1.z));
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
            if(((abs(_S515)) > 9.99999997475242708e-07f))
            {
                var _S519 : vec3<f32> = vec3<f32>(_S515);
                var Tg_0 : vec3<f32> = normalize((_S451 * vec3<f32>(_S512) - _S452 * vec3<f32>(_S513)) / _S519);
                var Tg_1 : vec3<f32> = normalize(Tg_0 - vec3<f32>(dot(Tg_0, d_2)) * d_2);
                var B_0 : vec3<f32> = cross(d_2, Tg_1);
                if(((dot(B_0, (_S452 * vec3<f32>(_S511) - _S451 * vec3<f32>(_S514)) / _S519)) < 0.0f))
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
    var _S520 : vec3<f32> = normalize(- _S443.posEye_0);
    var emissive_1 : vec3<f32>;
    if(mapped_0(u32(5)))
    {
        emissive_1 = _S503.emissive_0 * texels_0[i32(5)].xyz;
    }
    else
    {
        emissive_1 = _S503.emissive_0;
    }
    var _S521 : vec3<f32> = vec3<f32>(0.0f);
    var S_2 : Surface_0 = Surface_x24init_0(_S521, _S521, _S521, _S521, _S521, 0.0f, false, 0.0f, _S521, _S521, 0.0f);
    S_2.N_0 = N_3;
    S_2.V_0 = _S520;
    S_2.base_0 = base_3;
    S_2.physical_0 = _S444;
    S_2.specCol_0 = m_3.specular_0;
    if(!_S444)
    {
        _S441 = mapped_0(u32(6));
    }
    else
    {
        _S441 = false;
    }
    if(_S441)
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
    var _S522 : Material_0 = m_3;
    var _S523 : Material_0 = m_3;
    if(_S444)
    {
        _S441 = mapped_0(u32(6));
    }
    else
    {
        _S441 = false;
    }
    var roughness_3 : f32;
    var metallic_1 : f32;
    if(_S441)
    {
        var metallic_2 : f32 = _S522.metallic_0 * texels_0[i32(6)].z;
        roughness_3 = _S523.roughness_0 * texels_0[i32(6)].y;
        metallic_1 = metallic_2;
    }
    else
    {
        roughness_3 = _S523.roughness_0;
        metallic_1 = _S522.metallic_0;
    }
    var _S524 : f32 = max(roughness_3 * roughness_3, 0.0010000000474974513f);
    S_2.alpha2_0 = _S524 * _S524;
    S_2.NdV_0 = max(dot(N_3, _S520), 0.0f);
    S_2.F0_0 = mix(vec3<f32>(0.039999999105930328f), base_3, vec3<f32>(metallic_1));
    S_2.diffColor_0 = vec3<f32>((1.0f - metallic_1)) * base_3;
    var _S525 : u32 = lightIndices_0[I_0.lightStart_0];
    var j_2 : u32 = u32(0);
    var lit_0 : vec3<f32> = _S521;
    loop
    {
        if((j_2 < (_S525 + F_0.headlight_0)))
        {
        }
        else
        {
            break;
        }
        var _S526 : u32 = F_0.numLights_0;
        if((j_2 < _S525))
        {
            i_13 = lightIndices_0[I_0.lightStart_0 + u32(1) + j_2];
        }
        else
        {
            i_13 = _S526;
        }
        var _S527 : Light_std430_0 = lights_0[i_13];
        var att_1 : f32 = 1.0f;
        var L_2 : vec3<f32>;
        var _S528 : bool = resolveLight_0(&(_S527), _S443.posEye_0, &(L_2), &(att_1));
        if(!_S528)
        {
            j_2 = j_2 + u32(1);
            continue;
        }
        var _S529 : u32 = _S527.faceCount_0;
        if((_S527.faceCount_0) != u32(0))
        {
            att_1 = att_1 * visibility_0(_S527.firstFace_0, _S529, _S527.shadowIntensity_1, _S443.posEye_0, d_2);
        }
        lit_0 = lit_0 + lightTerm_0(S_2, L_2, _S527.color_1 * vec3<f32>(att_1), _S527.ambient_1 * vec3<f32>(att_1));
        j_2 = j_2 + u32(1);
    }
    i_13 = u32(0);
    loop
    {
        if(!classicSurface)
        {
            _S441 = !plainTextures;
        }
        else
        {
            _S441 = false;
        }
        if(_S441)
        {
            _S442 = (i_13 < (F_0.numProjectors_0));
        }
        else
        {
            _S442 = false;
        }
        if(_S442)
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
        var _S530 : u32 = i_13;
        var filt_0 : vec3<f32>;
        var _S531 : bool = projected_0(i_13, _S443.posWorld_0, &(filt_0));
        if(!_S531)
        {
            i_13 = i_13 + u32(1);
            continue;
        }
        var _S532 : bool = (F_0.projectors_0.data_2[_S530].parallel_0) != u32(0);
        var _S533 : vec3<f32> = F_0.projectors_0.data_2[_S530].at_0.xyz;
        var _S534 : vec3<f32> = select(_S533 - _S443.posEye_0, - _S533, _S532);
        var _S535 : f32 = length(_S534);
        var _S536 : vec3<f32> = select(_S521, _S534 / vec3<f32>(_S535), (_S535 > 9.999999960041972e-13f));
        if(((F_0.projectors_0.data_2[_S530].shadowIntensity_0) > 0.0f))
        {
            var _S537 : f32 = projectorVisibility_0(i_13, _S443.posEye_0, _S536, _S535);
            filt_0 = filt_0 * vec3<f32>(_S537);
        }
        lit_0 = lit_0 + lightTerm_0(S_2, select(select(vec3<f32>(0.0f, 0.0f, 1.0f), _S534 * vec3<f32>((1.0f / _S535)), (_S535 > 9.99999997475242708e-07f)), _S536, _S532), F_0.projectors_0.data_2[_S530].color_0.xyz * filt_0, F_0.projectors_0.data_2[_S530].ambient_0.xyz * filt_0);
        i_13 = i_13 + u32(1);
    }
    if(environmentLighting)
    {
        var _S538 : vec3<f32> = (((mat3x3<f32>(F_0.eyeToWorld_0.data_3[i32(0)][i32(0)], F_0.eyeToWorld_0.data_3[i32(0)][i32(1)], F_0.eyeToWorld_0.data_3[i32(0)][i32(2)], F_0.eyeToWorld_0.data_3[i32(1)][i32(0)], F_0.eyeToWorld_0.data_3[i32(1)][i32(1)], F_0.eyeToWorld_0.data_3[i32(1)][i32(2)], F_0.eyeToWorld_0.data_3[i32(2)][i32(0)], F_0.eyeToWorld_0.data_3[i32(2)][i32(1)], F_0.eyeToWorld_0.data_3[i32(2)][i32(2)])) * (N_3)));
        var _S539 : vec3<f32> = (((mat3x3<f32>(F_0.eyeToWorld_0.data_3[i32(0)][i32(0)], F_0.eyeToWorld_0.data_3[i32(0)][i32(1)], F_0.eyeToWorld_0.data_3[i32(0)][i32(2)], F_0.eyeToWorld_0.data_3[i32(1)][i32(0)], F_0.eyeToWorld_0.data_3[i32(1)][i32(1)], F_0.eyeToWorld_0.data_3[i32(1)][i32(2)], F_0.eyeToWorld_0.data_3[i32(2)][i32(0)], F_0.eyeToWorld_0.data_3[i32(2)][i32(1)], F_0.eyeToWorld_0.data_3[i32(2)][i32(2)])) * (reflect(- _S520, N_3))));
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
            var lit_1 : vec3<f32> = lit_0 + environmentTerm_0(envIndices_0[I_0.envStart_0 + j_2], S_2, roughness_3, _S538, _S539);
            j_2 = j_2 + u32(1);
            lit_0 = lit_1;
        }
    }
    if(mapped_0(u32(7)))
    {
        lit_0 = lit_0 * vec3<f32>(mix(1.0f, texels_0[i32(7)].x, m_3.occlusionStrength_0));
    }
    var lit_2 : vec3<f32> = lit_0 + emissive_1;
    if(_S444)
    {
        lit_0 = linearToSrgb_0(lit_2);
    }
    else
    {
        lit_0 = lit_2;
    }
    return vec4<f32>(applyFog_0(lit_0, _S443.posEye_0, _S443.tc3aFog_0.w), alpha_0);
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
    var _S540 : vec3<i32> = vec3<i32>(clamp(at_4, vec2<i32>(i32(0)), size_3(glyphAtlas_0) - vec2<i32>(i32(1))), i32(0));
    var _S541 : vec4<f32> = (textureLoad((glyphAtlas_0), ((_S540)).xy, ((_S540)).z));
    return min(_S541.x, _S541.w);
}

fn glyphCoverage_0( uv_9 : vec2<f32>) -> f32
{
    var _S542 : vec2<f32> = vec2<f32>(0.5f);
    var _S543 : vec2<f32> = vec2<f32>(size_3(glyphAtlas_0));
    var _S544 : vec2<f32> = clamp(uv_9, _S542 / _S543, vec2<f32>(1.0f) - _S542 / _S543) * _S543 - _S542;
    var _S545 : vec2<f32> = floor(_S544);
    var _S546 : vec2<i32> = vec2<i32>(_S545);
    var _S547 : vec2<f32> = _S544 - _S545;
    var _S548 : f32 = _S547.x;
    return mix(mix(ink_0(_S546), ink_0(_S546 + vec2<i32>(i32(1), i32(0))), _S548), mix(ink_0(_S546 + vec2<i32>(i32(0), i32(1))), ink_0(_S546 + vec2<i32>(i32(1), i32(1))), _S548), _S547.y);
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
    var _S549 : bool;
    if(!smoothText)
    {
        _S549 = (I_0.glyph_0) != u32(0);
    }
    else
    {
        _S549 = false;
    }
    if(_S549)
    {
        _S549 = ((glyphCoverage_0(v_4.uv23_0.zw)) < 0.5f);
    }
    else
    {
        _S549 = false;
    }
    return _S549;
}

fn shade_0( v_5 : VOut_0,  front_3 : bool,  sprite_1 : bool) -> vec4<f32>
{
    var _S550 : vec4<f32> = surfaceColor_0(v_5, front_3, sprite_1);
    if(cutAway_0(v_5))
    {
        discard;
    }
    return _S550;
}

override premultiply : bool = false;

fn storedBytes_0( c_19 : vec4<f32>) -> vec4<f32>
{
    var _S551 : vec4<f32> = vec4<f32>(255.0f);
    return floor(clamp(c_19, vec4<f32>(0.0f), vec4<f32>(1.0f)) * _S551 + vec4<f32>(0.5f)) / _S551;
}

fn primColor_0( c_20 : vec4<f32>) -> vec4<f32>
{
    var _S552 : bool;
    if(premultiply)
    {
        _S552 = (I_0.primitiveBlend_0) != u32(0);
    }
    else
    {
        _S552 = false;
    }
    if(_S552)
    {
        var _S553 : f32 = c_20.w;
        return vec4<f32>(c_20.xyz * vec3<f32>(_S553), _S553);
    }
    if(!byteTarget)
    {
        _S552 = true;
    }
    else
    {
        _S552 = (I_0.primitiveBlend_0) != u32(0);
    }
    if(_S552)
    {
        return c_20;
    }
    return storedBytes_0(c_20);
}

fn fsStamp_0( v_6 : ptr<function, VOut_0>) -> vec4<f32>
{
    var _S554 : bool;
    if((I_0.hasNormals_0) != u32(0))
    {
        _S554 = true;
    }
    else
    {
        _S554 = (I_0.pointSprite_0) != u32(0);
    }
    if(_S554)
    {
        var _S555 : vec4<f32> = shade_0((*v_6), true, (I_0.pointSprite_0) != u32(0));
        return primColor_0(_S555);
    }
    return primColor_0(vec4<f32>(select(I_0.material_0.emissive_0, (*v_6).color_2.xyz, (I_0.hasColors_0) != u32(0)), select(I_0.material_0.diffuse_0.w, (*v_6).color_2.w, (I_0.hasColors_0) == u32(2))));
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
    @location(5) uv01_5 : vec4<f32>,
    @location(6) uv23_5 : vec4<f32>,
    @location(7) posLocal_2 : vec3<f32>,
    @location(8) normalLocal_2 : vec3<f32>,
    @location(9) tc3aFog_2 : vec4<f32>,
    @location(10) tc3b_4 : vec3<f32>,
    @location(11) tc3c_4 : vec3<f32>,
    @location(12) tc3d_4 : vec3<f32>,
    @location(13) weights_5 : vec4<f32>,
};

@fragment
fn fsStamp( _S556 : pixelInput_0, @builtin(position) clip_5 : vec4<f32>) -> pixelOutput_0
{
    var _S557 : VOut_0 = VOut_0( clip_5, _S556.frame_2, _S556.posEye_7, _S556.normalEye_5, _S556.color_6, _S556.posWorld_2, _S556.uv01_5, _S556.uv23_5, _S556.posLocal_2, _S556.normalLocal_2, _S556.tc3aFog_2, _S556.tc3b_4, _S556.tc3c_4, _S556.tc3d_4, _S556.weights_5 );
    var _S558 : bool;
    if((I_0.hasNormals_0) != u32(0))
    {
        _S558 = true;
    }
    else
    {
        _S558 = (I_0.pointSprite_0) != u32(0);
    }
    if(_S558)
    {
        var _S559 : vec4<f32> = shade_0(_S557, true, (I_0.pointSprite_0) != u32(0));
        var _S560 : pixelOutput_0 = pixelOutput_0( primColor_0(_S559) );
        return _S560;
    }
    var _S561 : pixelOutput_0 = pixelOutput_0( primColor_0(vec4<f32>(select(I_0.material_0.emissive_0, _S556.color_6.xyz, (I_0.hasColors_0) != u32(0)), select(I_0.material_0.diffuse_0.w, _S556.color_6.w, (I_0.hasColors_0) == u32(2)))) );
    return _S561;
}

fn segmentOn_0( v_7 : VOut_0) -> bool
{
    var _S562 : bool;
    var _S563 : vec2<f32> = v_7.uv01_0.xy;
    var _S564 : vec2<f32> = v_7.uv01_0.zw;
    var _S565 : u32 = u32(v_7.uv23_0.y + 0.5f);
    var _S566 : f32 = select(0.0f, stampSide_0(I_0.lineWidth_0) * 0.5f, wideLine);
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
        var _S567 : i32 = k_6;
        var _S568 : f32 = abs(_S564[k_6]);
        if((_S568 < 0.0010000000474974513f))
        {
            _S562 = true;
        }
        else
        {
            if(!wideLine)
            {
                _S562 = (_S568 < (abs(_S564[i32(1) - k_6])));
            }
            else
            {
                _S562 = false;
            }
        }
        if(_S562)
        {
            k_6 = k_6 + i32(1);
            continue;
        }
        var _S569 : f32 = _S563[k_6] / _S564[_S567];
        var _S570 : f32 = _S566 / _S568;
        var _S571 : f32 = min(last_0, _S569 + _S570);
        first_2 = max(first_2, _S569 - _S570);
        last_0 = _S571;
        k_6 = k_6 + i32(1);
    }
    var _S572 : f32 = length(_S564);
    var _S573 : f32 = v_7.uv23_0.x;
    var _S574 : f32 = v_7.uv23_0.z;
    if(linetypeOn_0(_S565, _S573 + first_2 * _S572, _S574))
    {
        _S562 = true;
    }
    else
    {
        _S562 = linetypeOn_0(_S565, _S573 + last_0 * _S572, _S574);
    }
    return _S562;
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
    @location(5) uv01_6 : vec4<f32>,
    @location(6) uv23_6 : vec4<f32>,
    @location(7) posLocal_3 : vec3<f32>,
    @location(8) normalLocal_3 : vec3<f32>,
    @location(9) tc3aFog_3 : vec4<f32>,
    @location(10) tc3b_5 : vec3<f32>,
    @location(11) tc3c_5 : vec3<f32>,
    @location(12) tc3d_5 : vec3<f32>,
    @location(13) weights_6 : vec4<f32>,
};

@fragment
fn fsSegment( _S575 : pixelInput_1, @builtin(position) clip_6 : vec4<f32>) -> pixelOutput_1
{
    var _S576 : VOut_0;
    _S576.clip_1 = clip_6;
    _S576.frame_0 = _S575.frame_3;
    _S576.posEye_0 = _S575.posEye_8;
    _S576.normalEye_0 = _S575.normalEye_6;
    _S576.color_2 = _S575.color_7;
    _S576.posWorld_0 = _S575.posWorld_3;
    _S576.uv01_0 = _S575.uv01_6;
    _S576.uv23_0 = _S575.uv23_6;
    _S576.posLocal_0 = _S575.posLocal_3;
    _S576.normalLocal_0 = _S575.normalLocal_3;
    _S576.tc3aFog_0 = _S575.tc3aFog_3;
    _S576.tc3b_0 = _S575.tc3b_5;
    _S576.tc3c_0 = _S575.tc3c_5;
    _S576.tc3d_0 = _S575.tc3d_5;
    _S576.weights_0 = _S575.weights_6;
    var _S577 : bool;
    if(((_S576.uv23_0.y) < 1.5f))
    {
        _S577 = true;
    }
    else
    {
        _S577 = segmentOn_0(_S576);
    }
    var _S578 : vec4<f32> = vec4<f32>(0.0f);
    _S576.uv01_0 = _S578;
    _S576.uv23_0 = _S578;
    var _S579 : VOut_0 = _S576;
    var _S580 : vec4<f32> = fsStamp_0(&(_S579));
    if(!_S577)
    {
        discard;
    }
    var _S581 : pixelOutput_1 = pixelOutput_1( _S580 );
    return _S581;
}

fn hatchAt_0( pos_1 : vec2<f32>,  height_0 : i32) -> bool
{
    var _S582 : i32 = i32(pos_1.x);
    var _S583 : i32 = height_0 - i32(1) - i32(pos_1.y);
    var _S584 : bool = (_S582 % i32(8)) == i32(0);
    var _S585 : bool = (_S583 % i32(8)) == i32(0);
    var _S586 : bool = ((_S582 - _S583) % i32(8)) == i32(0);
    var _S587 : bool = ((_S582 + _S583) % i32(8)) == i32(0);
    var _S588 : bool;
    switch(I_0.hatchStyle_0)
    {
    case i32(2):
        {
            return _S584;
        }
    case i32(3):
        {
            return _S586;
        }
    case i32(4):
        {
            return _S587;
        }
    case i32(5):
        {
            if(_S584)
            {
                _S588 = true;
            }
            else
            {
                _S588 = _S585;
            }
            return _S588;
        }
    case i32(6):
        {
            if(_S586)
            {
                _S588 = true;
            }
            else
            {
                _S588 = _S587;
            }
            return _S588;
        }
    default :
        {
            return _S585;
        }
    }
}

fn triangleColor_0( v_8 : VOut_0,  front_4 : bool) -> vec4<f32>
{
    var _S589 : vec4<f32> = shade_0(v_8, front_4, false);
    var _S590 : bool;
    if((I_0.hatched_0) != u32(0))
    {
        _S590 = hatchAt_0(v_8.clip_1.xy, I_0.framebufferHeight_0);
    }
    else
    {
        _S590 = false;
    }
    if(_S590)
    {
        return vec4<f32>(applyFog_0(I_0.hatchColor_0, v_8.posEye_0, v_8.tc3aFog_0.w), _S589.w);
    }
    if(!fullCoverage)
    {
        _S590 = (I_0.filled_0) == u32(0);
    }
    else
    {
        _S590 = false;
    }
    if(_S590)
    {
        discard;
    }
    return _S589;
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
    @location(5) uv01_7 : vec4<f32>,
    @location(6) uv23_7 : vec4<f32>,
    @location(7) posLocal_4 : vec3<f32>,
    @location(8) normalLocal_4 : vec3<f32>,
    @location(9) tc3aFog_4 : vec4<f32>,
    @location(10) tc3b_6 : vec3<f32>,
    @location(11) tc3c_6 : vec3<f32>,
    @location(12) tc3d_6 : vec3<f32>,
    @location(13) weights_7 : vec4<f32>,
};

@fragment
fn fs( _S591 : pixelInput_2, @builtin(front_facing) front_5 : bool, @builtin(position) clip_7 : vec4<f32>) -> pixelOutput_2
{
    var _S592 : VOut_0 = VOut_0( clip_7, _S591.frame_4, _S591.posEye_9, _S591.normalEye_7, _S591.color_8, _S591.posWorld_4, _S591.uv01_7, _S591.uv23_7, _S591.posLocal_4, _S591.normalLocal_4, _S591.tc3aFog_4, _S591.tc3b_6, _S591.tc3c_6, _S591.tc3d_6, _S591.weights_7 );
    var _S593 : vec4<f32> = triangleColor_0(_S592, front_5);
    var _S594 : pixelOutput_2 = pixelOutput_2( primColor_0(_S593) );
    return _S594;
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
    @location(5) uv01_8 : vec4<f32>,
    @location(6) uv23_8 : vec4<f32>,
    @location(7) posLocal_5 : vec3<f32>,
    @location(8) normalLocal_5 : vec3<f32>,
    @location(9) tc3aFog_5 : vec4<f32>,
    @location(10) tc3b_7 : vec3<f32>,
    @location(11) tc3c_7 : vec3<f32>,
    @location(12) tc3d_7 : vec3<f32>,
    @location(13) weights_8 : vec4<f32>,
};

@fragment
fn fsCorner( _S595 : pixelInput_3, @builtin(position) clip_8 : vec4<f32>) -> pixelOutput_3
{
    var _S596 : VOut_0 = VOut_0( clip_8, _S595.frame_5, _S595.posEye_10, _S595.normalEye_8, _S595.color_9, _S595.posWorld_5, _S595.uv01_8, _S595.uv23_8, _S595.posLocal_5, _S595.normalLocal_5, _S595.tc3aFog_5, _S595.tc3b_7, _S595.tc3c_7, _S595.tc3d_7, _S595.weights_8 );
    var _S597 : vec4<f32> = triangleColor_0(_S596, ((dot(_S595.normalEye_8, _S595.posEye_10)) <= 0.0f));
    var _S598 : pixelOutput_3 = pixelOutput_3( primColor_0(_S597) );
    return _S598;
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
    @location(5) uv01_9 : vec4<f32>,
    @location(6) uv23_9 : vec4<f32>,
    @location(7) posLocal_6 : vec3<f32>,
    @location(8) normalLocal_6 : vec3<f32>,
    @location(9) tc3aFog_6 : vec4<f32>,
    @location(10) tc3b_8 : vec3<f32>,
    @location(11) tc3c_8 : vec3<f32>,
    @location(12) tc3d_8 : vec3<f32>,
    @location(13) weights_9 : vec4<f32>,
};

@fragment
fn fsText( _S599 : pixelInput_4, @builtin(front_facing) front_6 : bool, @builtin(sample_index) k_7 : u32, @builtin(position) clip_9 : vec4<f32>) -> pixelOutput_4
{
    var _S600 : VOut_0 = VOut_0( clip_9, _S599.frame_6, _S599.posEye_11, _S599.normalEye_9, _S599.color_10, _S599.posWorld_6, _S599.uv01_9, _S599.uv23_9, _S599.posLocal_6, _S599.normalLocal_6, _S599.tc3aFog_6, _S599.tc3b_8, _S599.tc3c_8, _S599.tc3d_8, _S599.weights_9 );
    var _S601 : u32 = (k_7 & (u32(3)));
    var _S602 : vec2<f32> = _S599.uv23_9.zw;
    var _S603 : vec2<f32> = _S602 + dpdxFine(_S602) * vec2<f32>(samples_0[_S601].x) + dpdyFine(_S602) * vec2<f32>(samples_0[_S601].y);
    var _S604 : vec4<f32> = triangleColor_0(_S600, front_6);
    var _S605 : vec4<f32> = primColor_0(_S604);
    if(((glyphCoverage_0(_S603)) < 0.5f))
    {
        discard;
    }
    var _S606 : pixelOutput_4 = pixelOutput_4( _S605 );
    return _S606;
}

struct pixelInput_5
{
    @interpolate(flat) @location(4) frame_7 : vec4<f32>,
    @location(0) posEye_12 : vec3<f32>,
    @location(1) normalEye_10 : vec3<f32>,
    @location(2) color_11 : vec4<f32>,
    @location(3) posWorld_7 : vec3<f32>,
    @location(5) uv01_10 : vec4<f32>,
    @location(6) uv23_10 : vec4<f32>,
    @location(7) posLocal_7 : vec3<f32>,
    @location(8) normalLocal_7 : vec3<f32>,
    @location(9) tc3aFog_7 : vec4<f32>,
    @location(10) tc3b_9 : vec3<f32>,
    @location(11) tc3c_9 : vec3<f32>,
    @location(12) tc3d_9 : vec3<f32>,
    @location(13) weights_10 : vec4<f32>,
};

@fragment
fn fsShadow( _S607 : pixelInput_5, @builtin(front_facing) front_7 : bool, @builtin(position) clip_10 : vec4<f32>)
{
    var _S608 : VOut_0 = VOut_0( clip_10, _S607.frame_7, _S607.posEye_12, _S607.normalEye_10, _S607.color_11, _S607.posWorld_7, _S607.uv01_10, _S607.uv23_10, _S607.posLocal_7, _S607.normalLocal_7, _S607.tc3aFog_7, _S607.tc3b_9, _S607.tc3c_9, _S607.tc3d_9, _S607.weights_10 );
    var _S609 : bool;
    if((I_0.filled_0) == u32(0))
    {
        if((I_0.hatched_0) == u32(0))
        {
            _S609 = true;
        }
        else
        {
            _S609 = !hatchAt_0(clip_10.xy, i32(1024));
        }
    }
    else
    {
        _S609 = false;
    }
    if(_S609)
    {
        discard;
    }
    var _S610 : vec4<f32> = shade_0(_S608, front_7, false);
    return;
}

fn triangleIds_0( first_3 : u32) -> vec3<u32>
{
    var _S611 : u32 = first_3 + u32(1);
    var _S612 : u32 = first_3 + u32(2);
    var _S613 : vec3<u32> = vec3<u32>(first_3, _S611, _S612);
    if((((I_0.indexed_0) & (u32(1)))) != u32(0))
    {
        return vec3<u32>(indices_0[first_3], indices_0[_S611], indices_0[_S612]);
    }
    return _S613;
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
    var _S614 : f32 = verts_0[vertexFloat_0(i_15, k_9)];
    var _S615 : bool;
    if(!wideVertex)
    {
        _S615 = true;
    }
    else
    {
        _S615 = (((I_0.coords3_0) & (u32(32)))) == u32(0);
    }
    if(_S615)
    {
        _S615 = true;
    }
    else
    {
        _S615 = (k_9 < u32(11));
    }
    if(_S615)
    {
        _S615 = true;
    }
    else
    {
        _S615 = (k_9 >= u32(31));
    }
    if(_S615)
    {
        return _S614;
    }
    return _S614 * verts_0[vertexFloat_0(i_15, u32(31) + select((k_9 - u32(19)) / u32(3), (k_9 - u32(11)) / u32(2), (k_9 < u32(19))))];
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
        var _S616 : u32 = u32(19) + u32(3) * k_10;
        tc3_1[k_10] = vec3<f32>(d_4[_S616], d_4[_S616 + u32(1)], d_4[_S616 + u32(2)]);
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
    var _S617 : u32 = vertexFloat_0(id_0, u32(0));
    return vec3<f32>(verts_0[_S617], verts_0[_S617 + u32(1)], verts_0[_S617 + u32(2)]);
}

fn encodeOct_0( v_9 : vec3<f32>) -> vec2<f32>
{
    var _S618 : vec2<f32> = v_9.xy / vec2<f32>(dot(abs(v_9), vec3<f32>(1.0f)));
    return select(_S618, wrapOct_0(_S618), ((v_9.z) < 0.0f));
}

fn frameOf_0( primitive_0 : u32,  ids_0 : vec3<u32>) -> vec4<f32>
{
    var _S619 : u32 = u32(4) * primitive_0;
    var _S620 : f32 = dash_0[_S619 + u32(2)];
    if(_S620 == 0.0f)
    {
        return vec4<f32>(2.0f);
    }
    var _S621 : vec3<f32> = localPosition_0(ids_0.x);
    var _S622 : mat4x4<f32> = (((mat4x4<f32>(F_0.view_1.data_1[i32(0)][i32(0)], F_0.view_1.data_1[i32(0)][i32(1)], F_0.view_1.data_1[i32(0)][i32(2)], F_0.view_1.data_1[i32(0)][i32(3)], F_0.view_1.data_1[i32(1)][i32(0)], F_0.view_1.data_1[i32(1)][i32(1)], F_0.view_1.data_1[i32(1)][i32(2)], F_0.view_1.data_1[i32(1)][i32(3)], F_0.view_1.data_1[i32(2)][i32(0)], F_0.view_1.data_1[i32(2)][i32(1)], F_0.view_1.data_1[i32(2)][i32(2)], F_0.view_1.data_1[i32(2)][i32(3)], F_0.view_1.data_1[i32(3)][i32(0)], F_0.view_1.data_1[i32(3)][i32(1)], F_0.view_1.data_1[i32(3)][i32(2)], F_0.view_1.data_1[i32(3)][i32(3)])) * (itemModel_0())));
    var _S623 : vec3<f32> = (((_S622) * (vec4<f32>(localPosition_0(ids_0.y) - _S621, 0.0f)))).xyz;
    var _S624 : vec3<f32> = (((_S622) * (vec4<f32>(localPosition_0(ids_0.z) - _S621, 0.0f)))).xyz;
    var _S625 : vec3<f32> = _S623 * vec3<f32>(dash_0[_S619]) + _S624 * vec3<f32>(dash_0[_S619 + u32(1)]);
    var _S626 : vec3<f32> = cross(_S623, _S624) * vec3<f32>(_S620);
    var _S627 : vec3<f32> = vec3<f32>(0.0f);
    var _S628 : bool;
    if((all((_S625 == _S627))))
    {
        _S628 = true;
    }
    else
    {
        _S628 = (all((_S626 == _S627)));
    }
    if(_S628)
    {
        return vec4<f32>(2.0f);
    }
    return vec4<f32>(encodeOct_0(_S625), encodeOct_0(_S626));
}

@vertex
fn vsMapped(@builtin(vertex_index) i_17 : u32) -> VOut_0
{
    var _S629 : u32 = i_17 % u32(3);
    var _S630 : vec3<u32> = triangleIds_0(i_17 - _S629);
    var o_5 : VOut_0 = captureVertex_0(_S630[_S629]);
    o_5.frame_0 = frameOf_0(i_17 / u32(3), _S630);
    return o_5;
}

struct Triangle_0
{
    @builtin(position) clip_11 : vec4<f32>,
    @interpolate(flat) @location(8) frame_8 : vec4<f32>,
    @interpolate(flat) @location(0) ids_1 : vec3<u32>,
    @interpolate(flat) @location(1) sampleIndex_0 : u32,
    @interpolate(flat) @location(2) ends_0 : vec3<u32>,
    @interpolate(flat) @location(3) weights_11 : vec3<f32>,
    @interpolate(flat) @location(4) screen0_0 : vec4<f32>,
    @interpolate(flat) @location(5) screen1_0 : vec4<f32>,
    @interpolate(flat) @location(6) screen2_0 : vec4<f32>,
};

fn Triangle_x24init_0( clip_12 : vec4<f32>,  frame_9 : vec4<f32>,  ids_2 : vec3<u32>,  sampleIndex_1 : u32,  ends_1 : vec3<u32>,  weights_12 : vec3<f32>,  screen0_1 : vec4<f32>,  screen1_1 : vec4<f32>,  screen2_1 : vec4<f32>) -> Triangle_0
{
    var _S631 : Triangle_0;
    _S631.clip_11 = clip_12;
    _S631.frame_8 = frame_9;
    _S631.ids_1 = ids_2;
    _S631.sampleIndex_0 = sampleIndex_1;
    _S631.ends_0 = ends_1;
    _S631.weights_11 = weights_12;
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

fn captureScreen_0( c_21 : vec4<f32>) -> vec4<f32>
{
    var _S633 : f32 = c_21.w;
    var _S634 : f32 = 1.0f / select(9.999999960041972e-13f, _S633, _S633 != 0.0f);
    var _S635 : vec3<f32> = c_21.xyz * vec3<f32>(_S634);
    var _S636 : vec2<f32> = vec2<f32>(0.5f);
    return vec4<f32>(F_0.origin_0 + (_S635.xy * _S636 + _S636) * F_0.viewport_0, _S635.z, _S634);
}

fn coveragePosition_0( c_22 : vec4<f32>) -> vec4<f32>
{
    var _S637 : vec2<f32> = captureScreen_0(c_22).xy - F_0.origin_0;
    var _S638 : vec2<f32> = vec2<f32>(16.0f);
    return vec4<f32>((vec2<f32>((vec2<i32>(sign((_S637))))) * floor(abs(_S637) * _S638 + vec2<f32>(0.5f)) / _S638 / F_0.viewport_0 * vec2<f32>(2.0f) - vec2<f32>(1.0f)) * vec2<f32>(c_22.w), c_22.zw);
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
    (*t_7).weights_11 = vec3<f32>(polygon_0[i32(0)].t_5, polygon_0[_S650].t_5, polygon_0[_S651].t_5);
    (*t_7).screen0_0 = captureScreen_0(polygon_0[i32(0)].clip_13);
    (*t_7).screen1_0 = captureScreen_0(polygon_0[_S650].clip_13);
    (*t_7).screen2_0 = captureScreen_0(polygon_0[_S651].clip_13);
    return;
}

@vertex
fn vsCapture(@builtin(vertex_index) i_19 : u32, @builtin(instance_index) instance_1 : u32) -> Triangle_0
{
    var _S652 : vec4<f32> = vec4<f32>(0.0f);
    var _S653 : vec3<u32> = vec3<u32>(u32(0));
    var t_8 : Triangle_0 = Triangle_x24init_0(_S652, _S652, _S653, u32(0), _S653, vec3<f32>(0.0f), _S652, _S652, _S652);
    t_8.sampleIndex_0 = instance_1;
    var _S654 : u32 = i_19 / u32(6) * u32(3);
    var _S655 : vec3<u32> = triangleIds_0(_S654);
    if((((I_0.indexed_0) & (u32(2)))) != u32(0))
    {
        t_8.frame_8 = frameOf_0(_S654 / u32(3), _S655);
    }
    clipTriangle_0(_S655, i_19, &(t_8));
    return t_8;
}

override cornerSide : f32 = 1.0f;

@vertex
fn vsCorner(@builtin(vertex_index) i_20 : u32, @builtin(instance_index) instance_2 : u32) -> VOut_0
{
    var o_6 : VOut_0 = captureVertex_0(i_20 / u32(6));
    var _S656 : vec2<f32> = o_6.clip_1.xy + (corner_0(corners_0[i_20 % u32(6)]) - vec2<f32>(0.5f)) * vec2<f32>(2.0f) * vec2<f32>(cornerSide) / F_0.viewport_0 * vec2<f32>(o_6.clip_1.w);
    o_6.clip_1.x = _S656.x;
    o_6.clip_1.y = _S656.y;
    return o_6;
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
        var _S657 : f32 = vertexValue_0(i_21, k_13);
        d_6[k_13] = _S657 + (vertexValue_0(j_3, k_13) - _S657) * t_9;
        k_13 = k_13 + u32(1);
    }
    return unpackVertex_0(d_6);
}

fn edge_0( a_11 : vec2<f32>,  b_9 : vec2<f32>,  p_11 : vec2<f32>) -> f32
{
    var _S658 : f32 = a_11.x;
    var _S659 : f32 = a_11.y;
    return (b_9.x - _S658) * (p_11.y - _S659) - (b_9.y - _S659) * (p_11.x - _S658);
}

fn edges_0( a_12 : vec2<f32>,  b_10 : vec2<f32>,  c_23 : vec2<f32>,  p_12 : vec2<f32>) -> vec3<f32>
{
    return vec3<f32>(edge_0(b_10, c_23, p_12), edge_0(c_23, a_12, p_12), edge_0(a_12, b_10, p_12));
}

override msaa : bool = false;

struct Fragment_0
{
    @location(0) color_12 : vec4<f32>,
    @builtin(frag_depth) depth_0 : f32,
};

fn Fragment_x24init_0( color_13 : vec4<f32>,  depth_1 : f32) -> Fragment_0
{
    var _S660 : Fragment_0;
    _S660.color_12 = color_13;
    _S660.depth_0 = depth_1;
    return _S660;
}

fn capture_0( t_10 : Triangle_0,  front_8 : bool) -> Fragment_0
{
    var _S661 : VOut_0 = edgeVertex_0(t_10.ids_1.x, t_10.ends_0.x, t_10.weights_11.x);
    var _S662 : VOut_0 = edgeVertex_0(t_10.ids_1.y, t_10.ends_0.y, t_10.weights_11.y);
    var _S663 : VOut_0 = edgeVertex_0(t_10.ids_1.z, t_10.ends_0.z, t_10.weights_11.z);
    var _S664 : vec2<f32> = t_10.screen0_0.xy;
    var _S665 : vec2<f32> = t_10.screen1_0.xy;
    var _S666 : vec2<f32> = t_10.screen2_0.xy;
    var _S667 : f32 = edge_0(_S664, _S665, _S666);
    if(((abs(_S667)) < 9.99999971718068537e-10f))
    {
        discard;
    }
    var _S668 : vec2<f32> = floor(t_10.clip_11.xy) + vec2<f32>(0.5f);
    var _S669 : vec2<f32> = vec2<f32>(_S668.x, f32(I_0.framebufferHeight_0) - _S668.y);
    var _S670 : vec3<f32> = vec3<f32>((1.0f / _S667));
    var _S671 : vec3<f32> = edges_0(_S664, _S665, _S666, _S669) * _S670 * vec3<f32>(t_10.screen0_0.w, t_10.screen1_0.w, t_10.screen2_0.w);
    var _S672 : f32 = _S671.x;
    var _S673 : f32 = _S671.y;
    var _S674 : f32 = _S671.z;
    var _S675 : f32 = _S672 + _S673 + _S674;
    var _S676 : f32 = select(0.0f, 1.0f / _S675, ((abs(_S675)) > 9.999999960041972e-13f));
    var _S677 : vec4<f32> = vec4<f32>(0.0f);
    var _S678 : vec3<f32> = vec3<f32>(0.0f);
    var v_10 : VOut_0 = VOut_x24init_0(_S677, _S677, _S678, _S678, _S677, _S678, _S677, _S677, _S678, _S678, _S677, _S678, _S678, _S678, _S677);
    v_10.frame_0 = t_10.frame_8;
    v_10.clip_1 = vec4<f32>(_S668, t_10.clip_11.zw);
    var _S679 : vec3<f32> = vec3<f32>(_S672);
    var _S680 : vec3<f32> = vec3<f32>(_S673);
    var _S681 : vec3<f32> = vec3<f32>(_S674);
    var _S682 : vec3<f32> = vec3<f32>(_S676);
    v_10.posEye_0 = (_S661.posEye_0 * _S679 + _S662.posEye_0 * _S680 + _S663.posEye_0 * _S681) * _S682;
    v_10.normalEye_0 = (_S661.normalEye_0 * _S679 + _S662.normalEye_0 * _S680 + _S663.normalEye_0 * _S681) * _S682;
    var _S683 : vec4<f32> = vec4<f32>(_S672);
    var _S684 : vec4<f32> = vec4<f32>(_S673);
    var _S685 : vec4<f32> = vec4<f32>(_S674);
    var _S686 : vec4<f32> = vec4<f32>(_S676);
    v_10.color_2 = (_S661.color_2 * _S683 + _S662.color_2 * _S684 + _S663.color_2 * _S685) * _S686;
    v_10.posWorld_0 = (_S661.posWorld_0 * _S679 + _S662.posWorld_0 * _S680 + _S663.posWorld_0 * _S681) * _S682;
    v_10.uv01_0 = (_S661.uv01_0 * _S683 + _S662.uv01_0 * _S684 + _S663.uv01_0 * _S685) * _S686;
    v_10.uv23_0 = (_S661.uv23_0 * _S683 + _S662.uv23_0 * _S684 + _S663.uv23_0 * _S685) * _S686;
    v_10.posLocal_0 = (_S661.posLocal_0 * _S679 + _S662.posLocal_0 * _S680 + _S663.posLocal_0 * _S681) * _S682;
    v_10.normalLocal_0 = (_S661.normalLocal_0 * _S679 + _S662.normalLocal_0 * _S680 + _S663.normalLocal_0 * _S681) * _S682;
    v_10.tc3aFog_0 = (_S661.tc3aFog_0 * _S683 + _S662.tc3aFog_0 * _S684 + _S663.tc3aFog_0 * _S685) * _S686;
    v_10.tc3b_0 = (_S661.tc3b_0 * _S679 + _S662.tc3b_0 * _S680 + _S663.tc3b_0 * _S681) * _S682;
    v_10.tc3c_0 = (_S661.tc3c_0 * _S679 + _S662.tc3c_0 * _S680 + _S663.tc3c_0 * _S681) * _S682;
    v_10.tc3d_0 = (_S661.tc3d_0 * _S679 + _S662.tc3d_0 * _S680 + _S663.tc3d_0 * _S681) * _S682;
    v_10.weights_0 = (_S661.weights_0 * _S683 + _S662.weights_0 * _S684 + _S663.weights_0 * _S685) * _S686;
    var _S687 : vec3<f32> = edges_0(_S664, _S665, _S666, _S669 + select(vec2<f32>(0.0f), offsets_0[t_10.sampleIndex_0], msaa)) * _S670;
    var _S688 : f32 = t_10.screen0_0.z;
    var _S689 : f32 = _S688 + _S687.y * (t_10.screen1_0.z - _S688) + _S687.z * (t_10.screen2_0.z - _S688);
    var o_7 : Fragment_0 = Fragment_x24init_0(_S677, 0.0f);
    var _S690 : vec4<f32> = triangleColor_0(v_10, front_8);
    o_7.color_12 = primColor_0(_S690);
    o_7.depth_0 = _S689;
    return o_7;
}

struct pixelInput_6
{
    @interpolate(flat) @location(8) frame_10 : vec4<f32>,
    @interpolate(flat) @location(0) ids_4 : vec3<u32>,
    @interpolate(flat) @location(1) sampleIndex_2 : u32,
    @interpolate(flat) @location(2) ends_2 : vec3<u32>,
    @interpolate(flat) @location(3) weights_13 : vec3<f32>,
    @interpolate(flat) @location(4) screen0_2 : vec4<f32>,
    @interpolate(flat) @location(5) screen1_2 : vec4<f32>,
    @interpolate(flat) @location(6) screen2_2 : vec4<f32>,
};

@fragment
fn fsCapture( _S691 : pixelInput_6, @builtin(front_facing) front_9 : bool, @builtin(sample_index) sampleIndex_3 : u32, @builtin(position) clip_15 : vec4<f32>) -> Fragment_0
{
    var _S692 : Triangle_0 = Triangle_0( clip_15, _S691.frame_10, _S691.ids_4, _S691.sampleIndex_2, _S691.ends_2, _S691.weights_13, _S691.screen0_2, _S691.screen1_2, _S691.screen2_2 );
    var _S693 : Fragment_0 = capture_0(_S692, front_9);
    var _S694 : bool;
    if(msaa)
    {
        _S694 = sampleIndex_3 != (_S691.sampleIndex_2);
    }
    else
    {
        _S694 = false;
    }
    if(_S694)
    {
        discard;
    }
    return _S693;
}

