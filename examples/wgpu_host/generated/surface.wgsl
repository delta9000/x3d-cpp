struct _MatrixStorage_float4x4std140_0
{
    @align(16) data_0 : array<vec4<f32>, i32(4)>,
};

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
    @align(16) model_0 : _MatrixStorage_float4x4std140_0,
    @align(16) normalModel_0 : _MatrixStorage_float4x4std140_0,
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
    @align(16) data_1 : array<Projector_std140_0, i32(4)>,
};

struct _MatrixStorage_float3x3std140_0
{
    @align(16) data_2 : array<vec4<f32>, i32(3)>,
};

struct _Array_std140_matrixx3Cfloatx2C4x2C4x3E48_0
{
    @align(16) data_3 : array<_MatrixStorage_float4x4std140_0, i32(48)>,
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
    @align(16) data_4 : array<Tex_std140_0, i32(10)>,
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
    @align(16) data_5 : array<vec3<f32>, i32(3)>,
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
    return mat4x4<f32>(I_0.model_0.data_0[i32(0)][i32(0)], I_0.model_0.data_0[i32(0)][i32(1)], I_0.model_0.data_0[i32(0)][i32(2)], I_0.model_0.data_0[i32(0)][i32(3)], I_0.model_0.data_0[i32(1)][i32(0)], I_0.model_0.data_0[i32(1)][i32(1)], I_0.model_0.data_0[i32(1)][i32(2)], I_0.model_0.data_0[i32(1)][i32(3)], I_0.model_0.data_0[i32(2)][i32(0)], I_0.model_0.data_0[i32(2)][i32(1)], I_0.model_0.data_0[i32(2)][i32(2)], I_0.model_0.data_0[i32(2)][i32(3)], I_0.model_0.data_0[i32(3)][i32(0)], I_0.model_0.data_0[i32(3)][i32(1)], I_0.model_0.data_0[i32(3)][i32(2)], I_0.model_0.data_0[i32(3)][i32(3)]);
}

fn snappedPosition_0( c_1 : vec4<f32>) -> vec4<f32>
{
    var _S1 : f32 = c_1.w;
    if((_S1 <= 0.0f))
    {
        return c_1;
    }
    var _S2 : vec2<f32> = vec2<f32>(8.0f) * F_0.viewport_0;
    var _S3 : vec2<f32> = vec2<f32>(_S1);
    var _S4 : vec2<f32> = vec2<f32>(1.0f);
    return vec4<f32>((floor((c_1.xy / _S3 + _S4) * _S2 + vec2<f32>(0.5f)) / _S2 - _S4) * _S3, c_1.zw);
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
fn vsDepth( _S5 : vertexInput_0, @builtin(instance_index) instance_0 : u32) -> vertexOutput_0
{
    var _S6 : vertexOutput_0 = vertexOutput_0( snappedPosition_0(((((((mat4x4<f32>(F_0.proj_1.data_0[i32(0)][i32(0)], F_0.proj_1.data_0[i32(0)][i32(1)], F_0.proj_1.data_0[i32(0)][i32(2)], F_0.proj_1.data_0[i32(0)][i32(3)], F_0.proj_1.data_0[i32(1)][i32(0)], F_0.proj_1.data_0[i32(1)][i32(1)], F_0.proj_1.data_0[i32(1)][i32(2)], F_0.proj_1.data_0[i32(1)][i32(3)], F_0.proj_1.data_0[i32(2)][i32(0)], F_0.proj_1.data_0[i32(2)][i32(1)], F_0.proj_1.data_0[i32(2)][i32(2)], F_0.proj_1.data_0[i32(2)][i32(3)], F_0.proj_1.data_0[i32(3)][i32(0)], F_0.proj_1.data_0[i32(3)][i32(1)], F_0.proj_1.data_0[i32(3)][i32(2)], F_0.proj_1.data_0[i32(3)][i32(3)])) * ((((mat4x4<f32>(F_0.view_1.data_0[i32(0)][i32(0)], F_0.view_1.data_0[i32(0)][i32(1)], F_0.view_1.data_0[i32(0)][i32(2)], F_0.view_1.data_0[i32(0)][i32(3)], F_0.view_1.data_0[i32(1)][i32(0)], F_0.view_1.data_0[i32(1)][i32(1)], F_0.view_1.data_0[i32(1)][i32(2)], F_0.view_1.data_0[i32(1)][i32(3)], F_0.view_1.data_0[i32(2)][i32(0)], F_0.view_1.data_0[i32(2)][i32(1)], F_0.view_1.data_0[i32(2)][i32(2)], F_0.view_1.data_0[i32(2)][i32(3)], F_0.view_1.data_0[i32(3)][i32(0)], F_0.view_1.data_0[i32(3)][i32(1)], F_0.view_1.data_0[i32(3)][i32(2)], F_0.view_1.data_0[i32(3)][i32(3)])) * (itemModel_0()))))))) * (vec4<f32>(_S5.p_0, 1.0f))))) );
    return _S6;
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
    var _S7 : VOut_0;
    _S7.clip_1 = clip_2;
    _S7.frame_0 = frame_1;
    _S7.posEye_0 = posEye_1;
    _S7.normalEye_0 = normalEye_1;
    _S7.color_2 = color_3;
    _S7.posWorld_0 = posWorld_1;
    _S7.uv01_0 = uv01_1;
    _S7.uv23_0 = uv23_1;
    _S7.posLocal_0 = posLocal_1;
    _S7.normalLocal_0 = normalLocal_1;
    _S7.tc3aFog_0 = tc3aFog_1;
    _S7.tc3b_0 = tc3b_1;
    _S7.tc3c_0 = tc3c_1;
    _S7.tc3d_0 = tc3d_1;
    _S7.weights_0 = weights_1;
    return _S7;
}

override shadowPass : bool = false;

fn product_0( a_1 : vec4<f32>,  b_1 : f32) -> vec4<f32>
{
    var _S8 : vec4<f32> = a_1 * vec4<f32>(b_1);
    var _S9 : vec4<f32> = vec4<f32>(0.0f);
    return select(_S8, _S9, _S8 == _S9);
}

fn transformColumn_0( m_0 : mat4x4<f32>,  v_0 : vec4<f32>) -> vec4<f32>
{
    return product_0(m_0[i32(0)], v_0.x) + product_0(m_0[i32(1)], v_0.y) + product_0(m_0[i32(2)], v_0.z) + product_0(m_0[i32(3)], v_0.w);
}

fn clipColumn_0( v_1 : vec4<f32>) -> vec4<f32>
{
    return transformColumn_0(mat4x4<f32>(F_0.proj_1.data_0[i32(0)][i32(0)], F_0.proj_1.data_0[i32(0)][i32(1)], F_0.proj_1.data_0[i32(0)][i32(2)], F_0.proj_1.data_0[i32(0)][i32(3)], F_0.proj_1.data_0[i32(1)][i32(0)], F_0.proj_1.data_0[i32(1)][i32(1)], F_0.proj_1.data_0[i32(1)][i32(2)], F_0.proj_1.data_0[i32(1)][i32(3)], F_0.proj_1.data_0[i32(2)][i32(0)], F_0.proj_1.data_0[i32(2)][i32(1)], F_0.proj_1.data_0[i32(2)][i32(2)], F_0.proj_1.data_0[i32(2)][i32(3)], F_0.proj_1.data_0[i32(3)][i32(0)], F_0.proj_1.data_0[i32(3)][i32(1)], F_0.proj_1.data_0[i32(3)][i32(2)], F_0.proj_1.data_0[i32(3)][i32(3)]), transformColumn_0(mat4x4<f32>(F_0.view_1.data_0[i32(0)][i32(0)], F_0.view_1.data_0[i32(0)][i32(1)], F_0.view_1.data_0[i32(0)][i32(2)], F_0.view_1.data_0[i32(0)][i32(3)], F_0.view_1.data_0[i32(1)][i32(0)], F_0.view_1.data_0[i32(1)][i32(1)], F_0.view_1.data_0[i32(1)][i32(2)], F_0.view_1.data_0[i32(1)][i32(3)], F_0.view_1.data_0[i32(2)][i32(0)], F_0.view_1.data_0[i32(2)][i32(1)], F_0.view_1.data_0[i32(2)][i32(2)], F_0.view_1.data_0[i32(2)][i32(3)], F_0.view_1.data_0[i32(3)][i32(0)], F_0.view_1.data_0[i32(3)][i32(1)], F_0.view_1.data_0[i32(3)][i32(2)], F_0.view_1.data_0[i32(3)][i32(3)]), v_1));
}

fn captureClip_0( p_1 : vec3<f32>) -> vec4<f32>
{
    var _S10 : mat4x4<f32> = itemModel_0();
    return transformColumn_0(mat4x4<f32>(clipColumn_0(_S10[i32(0)]), clipColumn_0(_S10[i32(1)]), clipColumn_0(_S10[i32(2)]), clipColumn_0(_S10[i32(3)])), vec4<f32>(p_1, 1.0f));
}

fn itemNormalModel_0() -> mat4x4<f32>
{
    return mat4x4<f32>(I_0.normalModel_0.data_0[i32(0)][i32(0)], I_0.normalModel_0.data_0[i32(0)][i32(1)], I_0.normalModel_0.data_0[i32(0)][i32(2)], I_0.normalModel_0.data_0[i32(0)][i32(3)], I_0.normalModel_0.data_0[i32(1)][i32(0)], I_0.normalModel_0.data_0[i32(1)][i32(1)], I_0.normalModel_0.data_0[i32(1)][i32(2)], I_0.normalModel_0.data_0[i32(1)][i32(3)], I_0.normalModel_0.data_0[i32(2)][i32(0)], I_0.normalModel_0.data_0[i32(2)][i32(1)], I_0.normalModel_0.data_0[i32(2)][i32(2)], I_0.normalModel_0.data_0[i32(2)][i32(3)], I_0.normalModel_0.data_0[i32(3)][i32(0)], I_0.normalModel_0.data_0[i32(3)][i32(1)], I_0.normalModel_0.data_0[i32(3)][i32(2)], I_0.normalModel_0.data_0[i32(3)][i32(3)]);
}

override environmentLighting : bool = false;

fn eyeNormal_0( n_0 : vec3<f32>) -> vec3<f32>
{
    var _S11 : vec3<f32> = (((itemNormalModel_0()) * (vec4<f32>(n_0, 0.0f)))).xyz;
    var _S12 : bool;
    if(environmentLighting)
    {
        _S12 = true;
    }
    else
    {
        _S12 = shadowPass;
    }
    if(_S12)
    {
        return (((transpose(mat3x3<f32>(F_0.eyeToWorld_0.data_2[i32(0)][i32(0)], F_0.eyeToWorld_0.data_2[i32(0)][i32(1)], F_0.eyeToWorld_0.data_2[i32(0)][i32(2)], F_0.eyeToWorld_0.data_2[i32(1)][i32(0)], F_0.eyeToWorld_0.data_2[i32(1)][i32(1)], F_0.eyeToWorld_0.data_2[i32(1)][i32(2)], F_0.eyeToWorld_0.data_2[i32(2)][i32(0)], F_0.eyeToWorld_0.data_2[i32(2)][i32(1)], F_0.eyeToWorld_0.data_2[i32(2)][i32(2)]))) * (_S11)));
    }
    return (((mat4x4<f32>(F_0.view_1.data_0[i32(0)][i32(0)], F_0.view_1.data_0[i32(0)][i32(1)], F_0.view_1.data_0[i32(0)][i32(2)], F_0.view_1.data_0[i32(0)][i32(3)], F_0.view_1.data_0[i32(1)][i32(0)], F_0.view_1.data_0[i32(1)][i32(1)], F_0.view_1.data_0[i32(1)][i32(2)], F_0.view_1.data_0[i32(1)][i32(3)], F_0.view_1.data_0[i32(2)][i32(0)], F_0.view_1.data_0[i32(2)][i32(1)], F_0.view_1.data_0[i32(2)][i32(2)], F_0.view_1.data_0[i32(2)][i32(3)], F_0.view_1.data_0[i32(3)][i32(0)], F_0.view_1.data_0[i32(3)][i32(1)], F_0.view_1.data_0[i32(3)][i32(2)], F_0.view_1.data_0[i32(3)][i32(3)])) * (vec4<f32>(_S11, 0.0f)))).xyz;
}

fn triangleVertex_0( p_2 : vec3<f32>,  n_1 : vec3<f32>,  c_2 : vec4<f32>,  fd_0 : f32,  uv01_2 : vec4<f32>,  uv23_2 : vec4<f32>,  tc3_0 : array<vec3<f32>, i32(4)>,  weights_2 : vec4<f32>) -> VOut_0
{
    var _S13 : vec4<f32> = vec4<f32>(0.0f);
    var _S14 : vec3<f32> = vec3<f32>(0.0f);
    var o_0 : VOut_0 = VOut_x24init_0(_S13, _S13, _S14, _S14, _S13, _S14, _S13, _S13, _S14, _S14, _S13, _S14, _S14, _S14, _S13);
    o_0.uv01_0 = uv01_2;
    o_0.uv23_0 = uv23_2;
    o_0.posLocal_0 = p_2;
    o_0.normalLocal_0 = n_1;
    o_0.tc3aFog_0 = vec4<f32>(tc3_0[i32(0)], fd_0);
    o_0.tc3b_0 = tc3_0[i32(1)];
    o_0.tc3c_0 = tc3_0[i32(2)];
    o_0.tc3d_0 = tc3_0[i32(3)];
    o_0.weights_0 = weights_2;
    var _S15 : vec4<f32> = vec4<f32>(p_2, 1.0f);
    var _S16 : mat4x4<f32> = itemModel_0();
    var _S17 : vec4<f32> = (((_S16) * (_S15)));
    o_0.posWorld_0 = _S17.xyz;
    var _S18 : bool;
    if(shadowPass)
    {
        _S18 = true;
    }
    else
    {
        _S18 = (F_0.splatDepth_0) != u32(0);
    }
    if(_S18)
    {
        var _S19 : mat4x4<f32> = (((mat4x4<f32>(F_0.view_1.data_0[i32(0)][i32(0)], F_0.view_1.data_0[i32(0)][i32(1)], F_0.view_1.data_0[i32(0)][i32(2)], F_0.view_1.data_0[i32(0)][i32(3)], F_0.view_1.data_0[i32(1)][i32(0)], F_0.view_1.data_0[i32(1)][i32(1)], F_0.view_1.data_0[i32(1)][i32(2)], F_0.view_1.data_0[i32(1)][i32(3)], F_0.view_1.data_0[i32(2)][i32(0)], F_0.view_1.data_0[i32(2)][i32(1)], F_0.view_1.data_0[i32(2)][i32(2)], F_0.view_1.data_0[i32(2)][i32(3)], F_0.view_1.data_0[i32(3)][i32(0)], F_0.view_1.data_0[i32(3)][i32(1)], F_0.view_1.data_0[i32(3)][i32(2)], F_0.view_1.data_0[i32(3)][i32(3)])) * (_S16)));
        o_0.clip_1 = select(captureClip_0(p_2), snappedPosition_0(((((((mat4x4<f32>(F_0.proj_1.data_0[i32(0)][i32(0)], F_0.proj_1.data_0[i32(0)][i32(1)], F_0.proj_1.data_0[i32(0)][i32(2)], F_0.proj_1.data_0[i32(0)][i32(3)], F_0.proj_1.data_0[i32(1)][i32(0)], F_0.proj_1.data_0[i32(1)][i32(1)], F_0.proj_1.data_0[i32(1)][i32(2)], F_0.proj_1.data_0[i32(1)][i32(3)], F_0.proj_1.data_0[i32(2)][i32(0)], F_0.proj_1.data_0[i32(2)][i32(1)], F_0.proj_1.data_0[i32(2)][i32(2)], F_0.proj_1.data_0[i32(2)][i32(3)], F_0.proj_1.data_0[i32(3)][i32(0)], F_0.proj_1.data_0[i32(3)][i32(1)], F_0.proj_1.data_0[i32(3)][i32(2)], F_0.proj_1.data_0[i32(3)][i32(3)])) * (_S19)))) * (_S15)))), shadowPass);
        o_0.posEye_0 = (((_S19) * (_S15))).xyz;
    }
    else
    {
        var _S20 : vec4<f32> = (((mat4x4<f32>(F_0.view_1.data_0[i32(0)][i32(0)], F_0.view_1.data_0[i32(0)][i32(1)], F_0.view_1.data_0[i32(0)][i32(2)], F_0.view_1.data_0[i32(0)][i32(3)], F_0.view_1.data_0[i32(1)][i32(0)], F_0.view_1.data_0[i32(1)][i32(1)], F_0.view_1.data_0[i32(1)][i32(2)], F_0.view_1.data_0[i32(1)][i32(3)], F_0.view_1.data_0[i32(2)][i32(0)], F_0.view_1.data_0[i32(2)][i32(1)], F_0.view_1.data_0[i32(2)][i32(2)], F_0.view_1.data_0[i32(2)][i32(3)], F_0.view_1.data_0[i32(3)][i32(0)], F_0.view_1.data_0[i32(3)][i32(1)], F_0.view_1.data_0[i32(3)][i32(2)], F_0.view_1.data_0[i32(3)][i32(3)])) * (_S17)));
        o_0.clip_1 = (((mat4x4<f32>(F_0.proj_1.data_0[i32(0)][i32(0)], F_0.proj_1.data_0[i32(0)][i32(1)], F_0.proj_1.data_0[i32(0)][i32(2)], F_0.proj_1.data_0[i32(0)][i32(3)], F_0.proj_1.data_0[i32(1)][i32(0)], F_0.proj_1.data_0[i32(1)][i32(1)], F_0.proj_1.data_0[i32(1)][i32(2)], F_0.proj_1.data_0[i32(1)][i32(3)], F_0.proj_1.data_0[i32(2)][i32(0)], F_0.proj_1.data_0[i32(2)][i32(1)], F_0.proj_1.data_0[i32(2)][i32(2)], F_0.proj_1.data_0[i32(2)][i32(3)], F_0.proj_1.data_0[i32(3)][i32(0)], F_0.proj_1.data_0[i32(3)][i32(1)], F_0.proj_1.data_0[i32(3)][i32(2)], F_0.proj_1.data_0[i32(3)][i32(3)])) * (_S20)));
        o_0.posEye_0 = _S20.xyz;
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
    var _S21 : vec4<f32> = vec4<f32>(1.0f);
    var q_0 : vec4<f32>;
    if((((I_0.coords3_0) & (u32(32)))) != u32(0))
    {
        q_0 = v_2.weights_3;
    }
    else
    {
        q_0 = _S21;
    }
    var _S22 : array<vec3<f32>, i32(4)> = array<vec3<f32>, i32(4)>( v_2.tc3a_0 * vec3<f32>(q_0.x), v_2.tc3b_2 * vec3<f32>(q_0.y), v_2.tc3c_2 * vec3<f32>(q_0.z), v_2.tc3d_2 * vec3<f32>(q_0.w) );
    return triangleVertex_0(v_2.p_3, v_2.n_2, v_2.c_3, v_2.fogDepth_0, v_2.uv01_3 * q_0.xxyy, v_2.uv23_3 * q_0.zzww, _S22, q_0);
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
fn vs( _S23 : vertexInput_1) -> VOut_0
{
    var _S24 : Vertex_0 = Vertex_0( _S23.p_4, _S23.n_3, _S23.c_4, _S23.fogDepth_1, _S23.uv01_4, _S23.uv23_4, _S23.tc3a_1, _S23.tc3b_3, _S23.tc3c_3, _S23.tc3d_3, _S23.weights_4 );
    return placedVertex_0(_S24);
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
    var _S25 : Prim_0;
    _S25.clip_3 = clip_4;
    _S25.posEye_2 = posEye_3;
    _S25.normalEye_2 = normalEye_3;
    _S25.color_4 = color_5;
    _S25.fog_0 = fog_1;
    _S25.world_0 = world_1;
    return _S25;
}

fn primVertex_0( i_0 : u32) -> Prim_0
{
    var _S26 : u32 = i_0 * u32(22);
    var _S27 : vec3<f32> = vec3<f32>(verts_0[_S26 + u32(3)], verts_0[_S26 + u32(4)], verts_0[_S26 + u32(5)]);
    var _S28 : vec4<f32> = (((itemModel_0()) * (vec4<f32>(vec3<f32>(verts_0[_S26], verts_0[_S26 + u32(1)], verts_0[_S26 + u32(2)]), 1.0f))));
    var _S29 : vec4<f32> = (((mat4x4<f32>(F_0.view_1.data_0[i32(0)][i32(0)], F_0.view_1.data_0[i32(0)][i32(1)], F_0.view_1.data_0[i32(0)][i32(2)], F_0.view_1.data_0[i32(0)][i32(3)], F_0.view_1.data_0[i32(1)][i32(0)], F_0.view_1.data_0[i32(1)][i32(1)], F_0.view_1.data_0[i32(1)][i32(2)], F_0.view_1.data_0[i32(1)][i32(3)], F_0.view_1.data_0[i32(2)][i32(0)], F_0.view_1.data_0[i32(2)][i32(1)], F_0.view_1.data_0[i32(2)][i32(2)], F_0.view_1.data_0[i32(2)][i32(3)], F_0.view_1.data_0[i32(3)][i32(0)], F_0.view_1.data_0[i32(3)][i32(1)], F_0.view_1.data_0[i32(3)][i32(2)], F_0.view_1.data_0[i32(3)][i32(3)])) * (_S28)));
    var r_0 : Prim_0;
    r_0.world_0 = _S28.xyz;
    r_0.posEye_2 = _S29.xyz;
    r_0.clip_3 = (((mat4x4<f32>(F_0.proj_1.data_0[i32(0)][i32(0)], F_0.proj_1.data_0[i32(0)][i32(1)], F_0.proj_1.data_0[i32(0)][i32(2)], F_0.proj_1.data_0[i32(0)][i32(3)], F_0.proj_1.data_0[i32(1)][i32(0)], F_0.proj_1.data_0[i32(1)][i32(1)], F_0.proj_1.data_0[i32(1)][i32(2)], F_0.proj_1.data_0[i32(1)][i32(3)], F_0.proj_1.data_0[i32(2)][i32(0)], F_0.proj_1.data_0[i32(2)][i32(1)], F_0.proj_1.data_0[i32(2)][i32(2)], F_0.proj_1.data_0[i32(2)][i32(3)], F_0.proj_1.data_0[i32(3)][i32(0)], F_0.proj_1.data_0[i32(3)][i32(1)], F_0.proj_1.data_0[i32(3)][i32(2)], F_0.proj_1.data_0[i32(3)][i32(3)])) * (_S29)));
    r_0.normalEye_2 = eyeNormal_0(_S27);
    r_0.color_4 = vec4<f32>(verts_0[_S26 + u32(6)], verts_0[_S26 + u32(7)], verts_0[_S26 + u32(8)], verts_0[_S26 + u32(9)]);
    r_0.fog_0 = verts_0[_S26 + u32(10)];
    return r_0;
}

fn lerpPrim_0( a_2 : Prim_0,  b_2 : Prim_0,  t_1 : f32) -> Prim_0
{
    var r_1 : Prim_0;
    var _S30 : vec4<f32> = vec4<f32>(t_1);
    r_1.clip_3 = mix(a_2.clip_3, b_2.clip_3, _S30);
    var _S31 : vec3<f32> = vec3<f32>(t_1);
    r_1.posEye_2 = mix(a_2.posEye_2, b_2.posEye_2, _S31);
    r_1.normalEye_2 = mix(a_2.normalEye_2, b_2.normalEye_2, _S31);
    r_1.color_4 = mix(a_2.color_4, b_2.color_4, _S30);
    r_1.fog_0 = mix(a_2.fog_0, b_2.fog_0, t_1);
    r_1.world_0 = mix(a_2.world_0, b_2.world_0, _S31);
    return r_1;
}

fn screen_0( c_5 : vec4<f32>) -> vec3<f32>
{
    var _S32 : vec3<f32> = c_5.xyz * vec3<f32>((1.0f / c_5.w));
    return vec3<f32>((_S32.xy * vec2<f32>(0.5f) + vec2<f32>(0.5f)) * F_0.viewport_0, _S32.z);
}

fn clipSegment_0( seg_0 : u32,  fa_0 : ptr<function, Prim_0>,  fb_0 : ptr<function, Prim_0>,  sa_0 : ptr<function, vec3<f32>>,  sb_0 : ptr<function, vec3<f32>>) -> bool
{
    var _S33 : bool;
    var _S34 : vec4<f32> = vec4<f32>(0.0f);
    var _S35 : vec3<f32> = vec3<f32>(0.0f);
    var _S36 : Prim_0 = Prim_x24init_0(_S34, _S35, _S35, _S34, 0.0f, _S35);
    (*fa_0) = _S36;
    (*fb_0) = _S36;
    (*sa_0) = _S35;
    (*sb_0) = _S35;
    var _S37 : u32 = u32(2) * seg_0;
    var _S38 : Prim_0 = primVertex_0(indices_0[_S37]);
    var _S39 : Prim_0 = primVertex_0(indices_0[_S37 + u32(1)]);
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
        var _S40 : i32 = k_0 / i32(2);
        var _S41 : f32 = select(-1.0f, 1.0f, ((k_0 & (i32(1)))) == i32(1));
        var da_0 : f32;
        var db_0 : f32;
        if((_S40 < i32(2)))
        {
            var _S42 : f32 = _S39.clip_3.w + _S41 * _S39.clip_3[_S40];
            da_0 = _S38.clip_3.w + _S41 * _S38.clip_3[_S40];
            db_0 = _S42;
        }
        else
        {
            if((_S41 < 0.0f))
            {
                var _S43 : f32 = _S39.clip_3.z;
                da_0 = _S38.clip_3.z;
                db_0 = _S43;
            }
            else
            {
                var _S44 : f32 = _S39.clip_3.w - _S39.clip_3.z;
                da_0 = _S38.clip_3.w - _S38.clip_3.z;
                db_0 = _S44;
            }
        }
        var _S45 : bool = (da_0 < 0.0f);
        if(_S45)
        {
            _S33 = (db_0 < 0.0f);
        }
        else
        {
            _S33 = false;
        }
        if(_S33)
        {
            leave_0 = -1.0f;
        }
        else
        {
            var enter_1 : f32;
            var leave_1 : f32;
            if(_S45)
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
                var _S46 : f32 = enter_1;
                enter_1 = enter_0;
                leave_1 = _S46;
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
    (*fa_0) = lerpPrim_0(_S38, _S39, enter_0);
    (*fb_0) = lerpPrim_0(_S38, _S39, leave_0);
    if((((*fa_0).clip_3.w) > 0.0f))
    {
        _S33 = (((*fb_0).clip_3.w) > 0.0f);
    }
    else
    {
        _S33 = false;
    }
    if(!_S33)
    {
        return false;
    }
    (*sa_0) = screen_0((*fa_0).clip_3);
    (*sb_0) = screen_0((*fb_0).clip_3);
    return true;
}

fn culled_0() -> VOut_0
{
    var _S47 : vec4<f32> = vec4<f32>(0.0f);
    var _S48 : vec3<f32> = vec3<f32>(0.0f);
    var o_1 : VOut_0 = VOut_x24init_0(_S47, _S47, _S48, _S48, _S47, _S48, _S47, _S47, _S48, _S48, _S47, _S48, _S48, _S48, _S47);
    o_1.clip_1 = vec4<f32>(2.0f, 2.0f, 2.0f, 1.0f);
    return o_1;
}

fn walkedOffset_0( seg_1 : u32) -> f32
{
    var first_0 : u32 = seg_1;
    loop
    {
        var _S49 : bool;
        if((first_0 > u32(0)))
        {
            var _S50 : u32 = u32(2) * first_0;
            _S49 = indices_0[_S50 - u32(1)] == indices_0[_S50];
        }
        else
        {
            _S49 = false;
        }
        if(_S49)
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
        var _S51 : bool = clipSegment_0(i_1, &(fa_1), &(fb_1), &(sa_1), &(sb_1));
        if(_S51)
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
    var _S52 : f32 = max(0.0f, along_0);
    var _S53 : f32 = _S52 - floor(_S52 / period_0) * period_0;
    i_2 = i32(0);
    var at_1 : f32 = _S53;
    loop
    {
        if((i_2 < n_4))
        {
        }
        else
        {
            break;
        }
        var _S54 : f32 = runs_0[i_2] * unit_0;
        if((at_1 < _S54))
        {
            return (i_2 % i32(2)) == i32(0);
        }
        var at_2 : f32 = at_1 - _S54;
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
    var _S55 : vec4<f32> = vec4<f32>(0.0f);
    var _S56 : vec3<f32> = vec3<f32>(0.0f);
    var o_2 : VOut_0 = VOut_x24init_0(_S55, _S55, _S56, _S56, _S55, _S56, _S55, _S55, _S56, _S56, _S55, _S56, _S56, _S56, _S55);
    o_2.clip_1 = vec4<f32>(px_0 / F_0.viewport_0 * vec2<f32>(2.0f) - vec2<f32>(1.0f), z_0, 1.0f);
    var _S57 : vec3<f32> = vec3<f32>(t_2);
    o_2.posEye_0 = mix(a_3.posEye_2, b_3.posEye_2, _S57);
    o_2.normalEye_0 = mix(a_3.normalEye_2, b_3.normalEye_2, _S57);
    o_2.color_2 = mix(a_3.color_4, b_3.color_4, vec4<f32>(t_2));
    o_2.tc3aFog_0[i32(3)] = mix(a_3.fog_0, b_3.fog_0, t_2);
    o_2.posWorld_0 = mix(a_3.world_0, b_3.world_0, _S57);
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
    var _S58 : bool = clipSegment_0(seg_3, &(fa_2), &(fb_2), &(sa_2), &(sb_2));
    if(!_S58)
    {
        return culled_0();
    }
    var _S59 : u32 = max(u32(1), u32(ceil(max(abs(sb_2.x - sa_2.x), abs(sb_2.y - sa_2.y)))));
    var _S60 : u32 = select(vertex_0, vertex_0 / u32(6), wideLine);
    if((_S60 > _S59))
    {
        return culled_0();
    }
    var _S61 : f32 = f32(_S60) / f32(_S59);
    var _S62 : u32 = u32(dash_0[i32(0)]);
    var _S63 : bool;
    if((_S62 > u32(1)))
    {
        _S63 = !linetypeOn_0(_S62, patternOffset_0(seg_3) + _S61 * length(sb_2.xy - sa_2.xy), dash_0[i32(1)]);
    }
    else
    {
        _S63 = false;
    }
    if(_S63)
    {
        return culled_0();
    }
    var _S64 : f32 = sa_2.z + (sb_2.z - sa_2.z) * _S61;
    if((_S64 <= 0.0f))
    {
        _S63 = true;
    }
    else
    {
        _S63 = (_S64 > 1.0f);
    }
    if(_S63)
    {
        return culled_0();
    }
    var _S65 : vec2<f32> = vec2<f32>(lround_0(sa_2.x + (sb_2.x - sa_2.x) * _S61), lround_0(sa_2.y + (sb_2.y - sa_2.y) * _S61));
    var _S66 : vec2<f32> = _S65 + vec2<f32>(0.5f);
    var px_1 : vec2<f32>;
    if(wideLine)
    {
        var _S67 : f32 = stampSide_0(I_0.lineWidth_0);
        px_1 = _S65 - vec2<f32>(floor(_S67 * 0.5f)) + corner_0(corners_2[vertex_0 % u32(6)]) * vec2<f32>(_S67);
    }
    else
    {
        px_1 = _S66;
    }
    return primOut_0(px_1, _S64, fa_2, fb_2, _S61);
}

@vertex
fn vsSegment(@builtin(vertex_index) vertex_1 : u32, @builtin(instance_index) seg_4 : u32) -> VOut_0
{
    var fa_3 : Prim_0;
    var fb_3 : Prim_0;
    var sa_3 : vec3<f32>;
    var sb_3 : vec3<f32>;
    var _S68 : bool = clipSegment_0(seg_4, &(fa_3), &(fb_3), &(sa_3), &(sb_3));
    if(!_S68)
    {
        return culled_0();
    }
    var _S69 : vec2<f32> = sb_3.xy - sa_3.xy;
    var _S70 : vec2<f32> = select(vec2<f32>(-1.0f), vec2<f32>(1.0f), (_S69 >= vec2<f32>(0.0f)));
    var end_0 : bool;
    var beyond_0 : f32;
    var centre_0 : f32;
    var offset_0 : vec2<f32>;
    if(wideLine)
    {
        var _S71 : f32 = stampSide_0(I_0.lineWidth_0);
        var _S72 : u32 = vertex_1 % u32(12);
        if(((fan_0[_S72]) >= u32(2)))
        {
            end_0 = ((fan_0[_S72]) <= u32(4));
        }
        else
        {
            end_0 = false;
        }
        var _S73 : f32 = _S71 * 0.5f;
        var centre_1 : f32 = _S73 - floor(_S73);
        var _S74 : vec2<f32> = around_0[fan_0[_S72]] * _S70 * vec2<f32>(_S71) * vec2<f32>(0.5f) + vec2<f32>(centre_1);
        beyond_0 = 0.0f;
        offset_0 = _S74;
        centre_0 = centre_1;
    }
    else
    {
        var _S75 : vec2<f32> = vec2<f32>(0.5f);
        var _S76 : vec2<f32> = corner_0(corners_1[vertex_1 % u32(6)]) - _S75;
        var _S77 : f32 = abs(_S69.x);
        var _S78 : f32 = abs(_S69.y);
        var _S79 : bool = (_S77 >= _S78);
        var _S80 : f32 = select(_S78, _S77, _S79);
        var _S81 : f32 = _S76.x;
        var _S82 : f32 = _S81 / max(_S80, 1.0f);
        var _S83 : f32 = _S76.y;
        var _S84 : vec2<f32> = select(vec2<f32>(1.0f, 0.0f), _S69 / vec2<f32>(max(_S80, 9.99999997475242708e-07f)), (_S80 > 0.0f)) * vec2<f32>(_S81) + select(vec2<f32>(_S83, 0.0f), vec2<f32>(0.0f, _S83), _S79) + _S75;
        end_0 = (_S81 > 0.0f);
        beyond_0 = _S82;
        offset_0 = _S84;
        centre_0 = 0.5f;
    }
    var _S85 : f32 = select(0.0f, 1.0f, end_0);
    var _S86 : f32 = _S85 + beyond_0;
    var _S87 : vec2<f32> = mix(sa_3, sb_3, vec3<f32>(_S85)).xy;
    var o_3 : VOut_0 = primOut_0(_S87 + offset_0, clamp(mix(sa_3.z, sb_3.z, _S86), 0.0f, 1.0f), fa_3, fb_3, _S86);
    if((u32(dash_0[i32(0)]) > u32(1)))
    {
        o_3.uv01_0 = vec4<f32>(_S87 - sa_3.xy + offset_0 - vec2<f32>(centre_0), _S69);
        o_3.uv23_0 = vec4<f32>(patternOffset_0(seg_4), dash_0[i32(0)], dash_0[i32(1)], 0.0f);
    }
    return o_3;
}

@vertex
fn vsPoint(@builtin(vertex_index) vertex_2 : u32, @builtin(instance_index) i_4 : u32) -> VOut_0
{
    var _S88 : Prim_0 = primVertex_0(indices_0[i_4]);
    var _S89 : f32 = _S88.clip_3.w;
    var _S90 : bool;
    if(!(_S89 > 0.0f))
    {
        _S90 = true;
    }
    else
    {
        _S90 = ((abs(_S88.clip_3.x)) > _S89);
    }
    if(_S90)
    {
        _S90 = true;
    }
    else
    {
        _S90 = ((abs(_S88.clip_3.y)) > _S89);
    }
    if(_S90)
    {
        return culled_0();
    }
    var _S91 : vec3<f32> = screen_0(_S88.clip_3);
    var _S92 : f32 = _S91.z;
    if((_S92 <= 0.0f))
    {
        _S90 = true;
    }
    else
    {
        _S90 = (_S92 > 1.0f);
    }
    if(_S90)
    {
        return culled_0();
    }
    var _S93 : f32 = length(_S88.posEye_2);
    var _S94 : f32 = I_0.pointAttenuation_0.x + I_0.pointAttenuation_0.y * _S93 + I_0.pointAttenuation_0.z * _S93 * _S93;
    var _S95 : f32 = I_0.pointMax_0;
    var size_2 : f32;
    if((_S94 > 0.0f))
    {
        var _S96 : f32 = I_0.pointScale_0 / _S94;
        size_2 = select(min(_S96, I_0.pointMax_0), I_0.pointMin_0, (_S96 < (I_0.pointMin_0)));
    }
    else
    {
        size_2 = _S95;
    }
    if(!(size_2 > 0.0f))
    {
        return culled_0();
    }
    var _S97 : f32 = stampSide_0(size_2);
    var _S98 : vec2<f32> = vec2<f32>(lround_0(_S91.x), lround_0(_S91.y)) - vec2<f32>(floor(_S97 * 0.5f));
    var o_4 : VOut_0 = primOut_0(_S98 + corner_0(vertex_2) * vec2<f32>(_S97), _S92, _S88, _S88, 0.0f);
    if((I_0.pointSprite_0) != u32(0))
    {
        o_4.uv01_0 = vec4<f32>(_S98 + F_0.origin_0, 1.0f / _S97, 0.0f);
    }
    return o_4;
}

fn perlinGrad_0( a_4 : i32,  b_4 : i32,  c_6 : i32,  dx_0 : f32,  dy_0 : f32,  dz_0 : f32,  seed_0 : u32) -> f32
{
    var h_0 : u32 = ((((((((u32(a_4) & (u32(255)))) * u32(374761393)) ^ ((((u32(b_4) & (u32(255)))) * u32(668265263))))) ^ ((((u32(c_6) & (u32(255)))) * u32(2246822519))))) ^ (seed_0));
    var h_1 : u32 = ((h_0 ^ (((h_0 >> (u32(13))))))) * u32(1274126177);
    var h_2 : u32 = (((h_1 ^ (((h_1 >> (u32(16))))))) & (u32(15)));
    var _S99 : f32 = select(dy_0, dx_0, (h_2 < u32(8)));
    var _S100 : bool = (h_2 < u32(4));
    var _S101 : bool;
    if(h_2 == u32(12))
    {
        _S101 = true;
    }
    else
    {
        _S101 = h_2 == u32(14);
    }
    var _S102 : f32 = select(select(dz_0, dx_0, _S101), dy_0, _S100);
    return select(_S99, - _S99, ((h_2 & (u32(1)))) != u32(0)) + select(_S102, - _S102, ((h_2 & (u32(2)))) != u32(0));
}

fn perlinNoise_0( p_5 : vec3<f32>,  seed_1 : u32) -> f32
{
    var _S103 : vec3<i32> = vec3<i32>(floor(p_5 % vec3<f32>(256.0f)));
    var _S104 : vec3<f32> = p_5 - floor(p_5);
    var _S105 : vec3<f32> = _S104 * _S104 * _S104 * (_S104 * (_S104 * vec3<f32>(6.0f) - vec3<f32>(15.0f)) + vec3<f32>(10.0f));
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
            var _S106 : i32 = _S103.x;
            var _S107 : i32 = _S103.y + j_0;
            var _S108 : i32 = _S103.z + k_1;
            var _S109 : f32 = _S104.x;
            var _S110 : f32 = _S104.y - f32(j_0);
            var _S111 : f32 = _S104.z - f32(k_1);
            b_5[j_0] = mix(perlinGrad_0(_S106, _S107, _S108, _S109, _S110, _S111, seed_1), perlinGrad_0(_S106 + i32(1), _S107, _S108, _S109 - 1.0f, _S110, _S111, seed_1), _S105.x);
            j_0 = j_0 + i32(1);
        }
        a_5[k_1] = mix(b_5[i32(0)], b_5[i32(1)], _S105.y);
        k_1 = k_1 + i32(1);
    }
    return mix(a_5[i32(0)], a_5[i32(1)], _S105.z);
}

fn genVec_0( mode_0 : u32,  slot_0 : u32,  pe_0 : vec3<f32>,  ne_0 : vec3<f32>,  pl_0 : vec3<f32>,  nlIn_0 : vec3<f32>,  front_0 : bool) -> vec3<f32>
{
    var _S112 : vec3<f32> = normalize(ne_0);
    var _S113 : vec3<f32> = select(- _S112, _S112, front_0);
    var _S114 : vec3<f32> = normalize(nlIn_0);
    var _S115 : vec3<f32> = select(- _S114, _S114, front_0);
    var _S116 : vec4<f32> = T_0.t_0.data_4[slot_0].gp0_0;
    var _S117 : vec4<f32> = T_0.t_0.data_4[slot_0].gp1_0;
    switch(mode_0)
    {
    case u32(5):
        {
            return _S115 * vec3<f32>(0.5f) + vec3<f32>(0.5f);
        }
    case u32(6):
        {
            return pl_0;
        }
    case u32(8), u32(9):
        {
            var _S118 : vec3<f32> = select(pe_0, pl_0, mode_0 == u32(8)) * _S116.xyz + vec3<f32>(_S116.w, _S117.x, _S117.y);
            return vec3<f32>(perlinNoise_0(_S118, u32(0)), perlinNoise_0(_S118, u32(1013)), perlinNoise_0(_S118, u32(2026)));
        }
    case u32(10), u32(11):
        {
            var _S119 : bool = mode_0 == u32(11);
            var _S120 : vec3<f32> = normalize(select(pe_0, pl_0 - _S116.yzw, _S119));
            var _S121 : vec3<f32> = - select(_S113, _S115, _S119);
            var _S122 : f32 = _S116.x;
            var _S123 : f32 = dot(_S121, _S120);
            var _S124 : f32 = 1.0f - _S122 * _S122 * (1.0f - _S123 * _S123);
            if((_S124 < 0.0f))
            {
                return vec3<f32>(0.0f);
            }
            return _S120 * vec3<f32>(_S122) - _S121 * vec3<f32>((_S122 * _S123 + sqrt(_S124)));
        }
    case u32(2):
        {
            return _S113;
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
            return _S113 * vec3<f32>(0.5f) + vec3<f32>(0.5f);
        }
    }
}

fn eyeSpaceGen_0( mode_1 : u32) -> bool
{
    var _S125 : bool;
    if(mode_1 == u32(2))
    {
        _S125 = true;
    }
    else
    {
        _S125 = mode_1 == u32(3);
    }
    if(_S125)
    {
        _S125 = true;
    }
    else
    {
        _S125 = mode_1 == u32(4);
    }
    if(_S125)
    {
        _S125 = true;
    }
    else
    {
        _S125 = mode_1 == u32(7);
    }
    if(_S125)
    {
        _S125 = true;
    }
    else
    {
        _S125 = mode_1 == u32(9);
    }
    if(_S125)
    {
        _S125 = true;
    }
    else
    {
        _S125 = mode_1 == u32(10);
    }
    return _S125;
}

struct CubeLookup_0
{
     uv_0 : vec2<f32>,
     face_0 : u32,
};

fn CubeLookup_x24init_0( uv_1 : vec2<f32>,  face_1 : u32) -> CubeLookup_0
{
    var _S126 : CubeLookup_0;
    _S126.uv_0 = uv_1;
    _S126.face_0 = face_1;
    return _S126;
}

fn cubeFaceUv_0( dir_1 : vec3<f32>) -> CubeLookup_0
{
    var _S127 : vec3<f32> = abs(dir_1);
    var _S128 : f32 = _S127.z;
    var _S129 : f32 = _S127.x;
    var _S130 : bool;
    if((_S128 >= _S129))
    {
        _S130 = (_S128 >= (_S127.y));
    }
    else
    {
        _S130 = false;
    }
    var uv_2 : vec2<f32>;
    var face_2 : u32;
    if(_S130)
    {
        var _S131 : f32 = dir_1.x / _S128;
        var _S132 : f32 = dir_1.y / _S128;
        if(((dir_1.z) < 0.0f))
        {
            uv_2 = vec2<f32>(_S131, _S132);
            face_2 = u32(0);
        }
        else
        {
            uv_2 = vec2<f32>(- _S131, _S132);
            face_2 = u32(1);
        }
    }
    else
    {
        var _S133 : f32 = _S127.y;
        if((_S129 >= _S133))
        {
            var _S134 : f32 = - dir_1.z / _S129;
            var _S135 : f32 = dir_1.y / _S129;
            if(((dir_1.x) > 0.0f))
            {
                uv_2 = vec2<f32>(- _S134, _S135);
                face_2 = u32(2);
            }
            else
            {
                uv_2 = vec2<f32>(_S134, _S135);
                face_2 = u32(3);
            }
        }
        else
        {
            var _S136 : f32 = dir_1.x / _S133;
            var _S137 : f32 = - dir_1.z / _S133;
            if(((dir_1.y) > 0.0f))
            {
                uv_2 = vec2<f32>(_S136, - _S137);
                face_2 = u32(4);
            }
            else
            {
                uv_2 = vec2<f32>(_S136, _S137);
                face_2 = u32(5);
            }
        }
    }
    var _S138 : vec2<f32> = vec2<f32>(0.5f);
    return CubeLookup_x24init_0(uv_2 * _S138 + _S138, face_2);
}

fn load_0( slot_1 : u32,  p_6 : vec2<i32>,  level_0 : u32,  layer_0 : u32) -> vec4<f32>
{
    switch(slot_1)
    {
    case u32(0):
        {
            var _S139 : vec4<i32> = vec4<i32>(p_6, i32(layer_0), i32(level_0));
            return (textureLoad((t0_0), ((_S139)).xy, i32(((_S139)).z), ((_S139)).w));
        }
    case u32(1):
        {
            var _S140 : vec4<i32> = vec4<i32>(p_6, i32(layer_0), i32(level_0));
            return (textureLoad((t1_0), ((_S140)).xy, i32(((_S140)).z), ((_S140)).w));
        }
    case u32(2):
        {
            var _S141 : vec4<i32> = vec4<i32>(p_6, i32(layer_0), i32(level_0));
            return (textureLoad((t2_0), ((_S141)).xy, i32(((_S141)).z), ((_S141)).w));
        }
    case u32(3):
        {
            var _S142 : vec4<i32> = vec4<i32>(p_6, i32(layer_0), i32(level_0));
            return (textureLoad((t3_0), ((_S142)).xy, i32(((_S142)).z), ((_S142)).w));
        }
    case u32(4):
        {
            var _S143 : vec4<i32> = vec4<i32>(p_6, i32(layer_0), i32(level_0));
            return (textureLoad((t4_0), ((_S143)).xy, i32(((_S143)).z), ((_S143)).w));
        }
    case u32(5):
        {
            var _S144 : vec4<i32> = vec4<i32>(p_6, i32(layer_0), i32(level_0));
            return (textureLoad((t5_0), ((_S144)).xy, i32(((_S144)).z), ((_S144)).w));
        }
    case u32(6):
        {
            var _S145 : vec4<i32> = vec4<i32>(p_6, i32(layer_0), i32(level_0));
            return (textureLoad((t6_0), ((_S145)).xy, i32(((_S145)).z), ((_S145)).w));
        }
    case u32(7):
        {
            var _S146 : vec4<i32> = vec4<i32>(p_6, i32(layer_0), i32(level_0));
            return (textureLoad((t7_0), ((_S146)).xy, i32(((_S146)).z), ((_S146)).w));
        }
    case u32(8):
        {
            var _S147 : vec4<i32> = vec4<i32>(p_6, i32(layer_0), i32(level_0));
            return (textureLoad((t8_0), ((_S147)).xy, i32(((_S147)).z), ((_S147)).w));
        }
    case u32(9):
        {
            var _S148 : vec4<i32> = vec4<i32>(p_6, i32(layer_0), i32(level_0));
            return (textureLoad((t9_0), ((_S148)).xy, i32(((_S148)).z), ((_S148)).w));
        }
    default :
        {
            return vec4<f32>(1.0f);
        }
    }
}

fn unormBytes_0( texel_0 : vec4<f32>) -> vec4<f32>
{
    var _S149 : vec4<f32> = round(texel_0 * vec4<f32>(255.0f));
    return (vec4<f32>((vec4<u32>(_S149) << (vec4<u32>(u32(8))))) + _S149 * vec4<f32>(1.0039216279983521f)) * vec4<f32>(1.52587890625e-05f);
}

fn srgbToLinear_0( c_7 : vec3<f32>) -> vec3<f32>
{
    return select(pow((c_7 + vec3<f32>(0.054999999701976776f)) / vec3<f32>(1.0549999475479126f), vec3<f32>(2.4000000953674316f)), c_7 / vec3<f32>(12.920000076293945f), (c_7 <= vec3<f32>(0.040449999272823334f)));
}

fn decode_0( c_8 : vec4<f32>) -> vec4<f32>
{
    return vec4<f32>(srgbToLinear_0(c_8.xyz), c_8.w);
}

fn fetch_0( slot_2 : u32,  p_7 : vec2<i32>,  level_1 : u32,  layer_1 : u32) -> vec4<f32>
{
    var _S150 : vec4<f32> = unormBytes_0(load_0(slot_2, p_7, level_1, layer_1));
    return select(_S150, decode_0(_S150), (T_0.t_0.data_4[slot_2].srgb_0) != u32(0));
}

fn faceTexel_0( slot_3 : u32,  f_0 : vec4<f32>,  x_1 : i32,  y_0 : i32) -> vec4<f32>
{
    return fetch_0(slot_3, vec2<i32>(clamp(x_1, i32(0), i32(f_0.y) - i32(1)), clamp(y_0, i32(0), i32(f_0.z) - i32(1)) + i32(f_0.x)), u32(0), u32(f_0.w) - u32(1));
}

fn sampleCube_0( slot_4 : u32,  dir_2 : vec3<f32>) -> vec4<f32>
{
    var _S151 : bool;
    if((T_0.t_0.data_4[slot_4].bound_0) == u32(0))
    {
        _S151 = true;
    }
    else
    {
        _S151 = (all((dir_2 == vec3<f32>(0.0f))));
    }
    if(_S151)
    {
        return vec4<f32>(1.0f);
    }
    var _S152 : CubeLookup_0 = cubeFaceUv_0(dir_2);
    var _S153 : vec4<f32> = T_0.t_0.data_4[slot_4].faces_0[_S152.face_0];
    if((T_0.t_0.data_4[slot_4].faces_0[_S152.face_0].w) == 0.0f)
    {
        return vec4<f32>(1.0f);
    }
    var _S154 : vec2<f32> = vec2<f32>(_S153.y, _S153.z);
    var _S155 : vec2<f32> = vec2<f32>(0.5f);
    var _S156 : vec2<f32> = _S155 / _S154;
    var _S157 : vec2<f32> = clamp(_S152.uv_0, _S156, vec2<f32>(1.0f) - _S156) * _S154 - _S155;
    var _S158 : u32 = T_0.t_0.data_4[slot_4].mag_1;
    if((T_0.t_0.data_4[slot_4].mag_1) == u32(3))
    {
        _S151 = true;
    }
    else
    {
        _S151 = _S158 == u32(4);
    }
    if(_S151)
    {
        return faceTexel_0(slot_4, _S153, i32(floor(_S157.x + 0.5f)), i32(floor(_S157.y + 0.5f)));
    }
    var _S159 : i32 = i32(floor(_S157.x));
    var _S160 : i32 = i32(floor(_S157.y));
    var _S161 : vec2<f32> = _S157 - floor(_S157);
    var _S162 : vec4<f32> = faceTexel_0(slot_4, _S153, _S159, _S160);
    var _S163 : i32 = _S160 + i32(1);
    var _S164 : vec4<f32> = faceTexel_0(slot_4, _S153, _S159, _S163);
    var _S165 : i32 = _S159 + i32(1);
    var _S166 : vec4<f32> = vec4<f32>(_S161.x);
    var _S167 : vec4<f32> = _S162 + (faceTexel_0(slot_4, _S153, _S165, _S160) - _S162) * _S166;
    return _S167 + (_S164 + (faceTexel_0(slot_4, _S153, _S165, _S163) - _S164) * _S166 - _S167) * vec4<f32>(_S161.y);
}

fn transformUv_0( slot_5 : u32,  uv_3 : vec2<f32>) -> vec2<f32>
{
    var _S168 : vec3<f32> = vec3<f32>(uv_3, 1.0f);
    var _S169 : f32 = dot(T_0.t_0.data_4[slot_5].gx2_0.xyz, _S168);
    return vec2<f32>(dot(T_0.t_0.data_4[slot_5].gx0_0.xyz, _S168), dot(T_0.t_0.data_4[slot_5].gx1_0.xyz, _S168)) / vec2<f32>(select(1.0f, _S169, _S169 != 0.0f));
}

fn genUv_0( slot_6 : u32,  pe_1 : vec3<f32>,  ne_1 : vec3<f32>,  pl_1 : vec3<f32>,  nl_0 : vec3<f32>,  front_1 : bool) -> vec2<f32>
{
    return transformUv_0(slot_6, genVec_0(T_0.t_0.data_4[slot_6].genMode_0, slot_6, pe_1, ne_1, pl_1, nl_0, front_1).xy);
}

fn volTexel_0( slot_7 : u32,  i_5 : vec3<i32>) -> vec4<f32>
{
    var _S170 : vec3<i32> = vec3<i32>(T_0.t_0.data_4[slot_7].faces_0[i32(0)].xyz);
    var _S171 : vec4<f32> = T_0.t_0.data_4[slot_7].faces_0[i32(1)];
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
        if((_S171[a_6]) == 1.0f)
        {
            var _S172 : i32 = a_6;
            var _S173 : i32 = a_6;
            var _S174 : i32 = i_5[a_6] % _S170[a_6];
            var _S175 : i32 = (_S174 + _S170[_S173]) % _S170[_S173];
            j_1[_S172] = _S175;
        }
        else
        {
            j_1[a_6] = clamp(i_5[a_6], i32(0), _S170[a_6] - i32(1));
        }
        a_6 = a_6 + i32(1);
    }
    var _S176 : i32 = i32(T_0.t_0.data_4[slot_7].faces_0[i32(0)].w);
    var _S177 : i32 = j_1.x;
    var _S178 : i32 = j_1.y;
    var _S179 : i32 = j_1.z % _S176;
    var _S180 : vec2<i32> = vec2<i32>(_S177, _S178 + _S179 * _S170.y);
    var _S181 : i32 = j_1.z / _S176;
    return load_0(slot_7, _S180, u32(0), u32(_S181));
}

fn sample3D_0( slot_8 : u32,  strIn_0 : vec3<f32>) -> vec4<f32>
{
    if((T_0.t_0.data_4[slot_8].bound_0) == u32(0))
    {
        return vec4<f32>(1.0f);
    }
    var _S182 : vec4<f32> = (((mat4x4<f32>(T_0.t_0.data_4[slot_8].m3d_0.data_0[i32(0)][i32(0)], T_0.t_0.data_4[slot_8].m3d_0.data_0[i32(0)][i32(1)], T_0.t_0.data_4[slot_8].m3d_0.data_0[i32(0)][i32(2)], T_0.t_0.data_4[slot_8].m3d_0.data_0[i32(0)][i32(3)], T_0.t_0.data_4[slot_8].m3d_0.data_0[i32(1)][i32(0)], T_0.t_0.data_4[slot_8].m3d_0.data_0[i32(1)][i32(1)], T_0.t_0.data_4[slot_8].m3d_0.data_0[i32(1)][i32(2)], T_0.t_0.data_4[slot_8].m3d_0.data_0[i32(1)][i32(3)], T_0.t_0.data_4[slot_8].m3d_0.data_0[i32(2)][i32(0)], T_0.t_0.data_4[slot_8].m3d_0.data_0[i32(2)][i32(1)], T_0.t_0.data_4[slot_8].m3d_0.data_0[i32(2)][i32(2)], T_0.t_0.data_4[slot_8].m3d_0.data_0[i32(2)][i32(3)], T_0.t_0.data_4[slot_8].m3d_0.data_0[i32(3)][i32(0)], T_0.t_0.data_4[slot_8].m3d_0.data_0[i32(3)][i32(1)], T_0.t_0.data_4[slot_8].m3d_0.data_0[i32(3)][i32(2)], T_0.t_0.data_4[slot_8].m3d_0.data_0[i32(3)][i32(3)])) * (vec4<f32>(strIn_0, 1.0f))));
    var _S183 : f32 = _S182.w;
    var _S184 : vec3<f32> = _S182.xyz / vec3<f32>(select(1.0f, _S183, _S183 != 0.0f));
    var _S185 : vec3<f32> = T_0.t_0.data_4[slot_8].faces_0[i32(0)].xyz;
    var _S186 : vec4<f32> = T_0.t_0.data_4[slot_8].faces_0[i32(1)];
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
        var _S187 : i32 = a_7;
        var _S188 : i32 = a_7;
        var x_2 : f32;
        var _S189 : bool;
        if((_S186[a_7]) == 5.0f)
        {
            var _S190 : f32 = _S184[_S187] - 2.0f * floor(_S184[_S187] * 0.5f);
            x_2 = select(_S190, 2.0f - _S190, (_S190 > 1.0f));
        }
        else
        {
            if((_S186[_S188]) == 2.0f)
            {
                _S189 = true;
            }
            else
            {
                _S189 = (_S186[_S188]) == 4.0f;
            }
            if(_S189)
            {
                if((_S186.w) != 0.0f)
                {
                    var _S191 : bool;
                    if((_S186[_S188]) == 4.0f)
                    {
                        if(((_S184[_S187]) < 0.0f))
                        {
                            _S191 = true;
                        }
                        else
                        {
                            _S191 = ((_S184[_S187]) >= 1.0f);
                        }
                    }
                    else
                    {
                        _S191 = false;
                    }
                    if(_S191)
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
                    var _S192 : i32 = a_7;
                    var _S193 : f32 = select(0.0f, 0.5f / _S185[a_7], (_S186[_S188]) == 4.0f);
                    var _S194 : f32 = clamp(_S184[_S187], - _S193, 1.0f + _S193) * _S185[a_7];
                    if((_S194 < 0.5f))
                    {
                        x_2 = inside_0 * (0.5f + _S194);
                    }
                    else
                    {
                        if((_S194 > (_S185[_S192] - 0.5f)))
                        {
                            x_2 = inside_0 * (_S185[_S192] + 0.5f - _S194);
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
            var _S195 : f32 = x_2;
            x_2 = _S184[_S187];
            inside_0 = _S195;
        }
        if(x_2 != x_2)
        {
            _S189 = true;
        }
        else
        {
            _S189 = ((abs(x_2)) > 3.39999995214436425e+38f);
        }
        if(_S189)
        {
            c_9[a_7] = 0.0f;
        }
        else
        {
            if((_S186[_S188]) == 1.0f)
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
    if((_S186.w) != 0.0f)
    {
        var _S196 : vec4<f32> = volTexel_0(slot_8, vec3<i32>(floor(c_9 * _S185)));
        return select(T_0.t_0.data_4[slot_8].border_1, select(_S196, decode_0(_S196), (T_0.t_0.data_4[slot_8].srgb_0) != u32(0)), inside_0 == 1.0f);
    }
    var _S197 : vec3<f32> = c_9 * _S185 - vec3<f32>(0.5f);
    var _S198 : vec3<f32> = floor(_S197);
    var _S199 : vec3<i32> = vec3<i32>(_S198);
    var _S200 : vec3<f32> = _S197 - _S198;
    var _S201 : vec4<f32> = vec4<f32>(0.0f);
    var k_2 : i32 = i32(0);
    var sum_0 : vec4<f32> = _S201;
    loop
    {
        if((k_2 < i32(8)))
        {
        }
        else
        {
            break;
        }
        var _S202 : i32 = (k_2 & (i32(1)));
        var _S203 : i32 = (((k_2 >> (u32(1)))) & (i32(1)));
        var _S204 : i32 = (((k_2 >> (u32(2)))) & (i32(1)));
        var _S205 : f32 = _S200.x;
        var _S206 : f32 = _S200.y;
        var _S207 : f32 = _S200.z;
        var _S208 : f32 = select(1.0f - _S205, _S205, _S202 == i32(1)) * select(1.0f - _S206, _S206, _S203 == i32(1)) * select(1.0f - _S207, _S207, _S204 == i32(1));
        var _S209 : vec4<f32> = volTexel_0(slot_8, _S199 + vec3<i32>(_S202, _S203, _S204));
        var sum_1 : vec4<f32> = sum_0 + _S209 * vec4<f32>(_S208);
        k_2 = k_2 + i32(1);
        sum_0 = sum_1;
    }
    var sum_2 : vec4<f32> = select(sum_0, decode_0(sum_0), (T_0.t_0.data_4[slot_8].srgb_0) != u32(0));
    if(inside_0 == 1.0f)
    {
        return sum_2;
    }
    return mix(T_0.t_0.data_4[slot_8].border_1, sum_2, vec4<f32>(inside_0));
}

fn levelSize_0( slot_9 : u32,  level_2 : u32) -> vec2<i32>
{
    var _S210 : vec2<i32> = vec2<i32>(T_0.t_0.data_4[slot_9].size_0);
    return max(vec2<i32>(i32(1)), vec2<i32>(((_S210.x) >> (level_2)), ((_S210.y) >> (level_2))));
}

fn wrapf_0( c_10 : f32,  m_1 : u32,  n_5 : i32) -> f32
{
    var _S211 : f32 = 0.5f / f32(n_5);
    if(m_1 == u32(1))
    {
        return c_10 - floor(c_10);
    }
    if(m_1 == u32(5))
    {
        var _S212 : f32 = floor(c_10);
        var _S213 : f32 = c_10 - _S212;
        return clamp(select(_S213, 1.0f - _S213, ((i32(_S212) & (i32(1)))) != i32(0)), _S211, 1.0f - _S211);
    }
    if(m_1 == u32(2))
    {
        return clamp(c_10, 0.0f, 1.0f);
    }
    if(m_1 == u32(3))
    {
        return clamp(c_10, _S211, 1.0f - _S211);
    }
    if(m_1 == u32(4))
    {
        return clamp(c_10, - _S211, 1.0f + _S211);
    }
    return clamp(c_10, 0.0f, 1.0f);
}

fn wrapIndex_0( x_3 : i32,  n_6 : i32,  m_2 : u32) -> i32
{
    if(m_2 == u32(1))
    {
        var _S214 : i32 = x_3 % n_6;
        var _S215 : i32 = (_S214 + n_6) % n_6;
        return _S215;
    }
    if(m_2 == u32(5))
    {
        var _S216 : i32 = i32(2) * n_6;
        var _S217 : i32 = x_3 % _S216;
        var _S218 : i32 = (_S217 + _S216) % _S216;
        return select(_S216 - i32(1) - _S218, _S218, (_S218 < n_6));
    }
    if(m_2 == u32(3))
    {
        return clamp(x_3, i32(0), n_6 - i32(1));
    }
    var _S219 : bool;
    if((x_3 < i32(0)))
    {
        _S219 = true;
    }
    else
    {
        _S219 = (x_3 >= n_6);
    }
    if(_S219)
    {
        return i32(-1);
    }
    return x_3;
}

fn texel_1( slot_10 : u32,  level_3 : u32,  x_4 : i32,  y_1 : i32) -> vec4<f32>
{
    var _S220 : vec2<i32> = levelSize_0(slot_10, level_3);
    var _S221 : vec2<u32> = T_0.t_0.data_4[slot_10].wrap_1;
    var _S222 : i32 = wrapIndex_0(x_4, _S220.x, T_0.t_0.data_4[slot_10].wrap_1.x);
    var _S223 : i32 = wrapIndex_0(y_1, _S220.y, _S221.y);
    var _S224 : bool;
    if((_S222 < i32(0)))
    {
        _S224 = true;
    }
    else
    {
        _S224 = (_S223 < i32(0));
    }
    if(_S224)
    {
        return T_0.t_0.data_4[slot_10].border_1;
    }
    return fetch_0(slot_10, vec2<i32>(_S222, _S223), level_3, u32(0));
}

fn nearestTexel_0( slot_11 : u32,  level_4 : u32,  fx_0 : f32,  fy_0 : f32) -> vec4<f32>
{
    var _S225 : vec2<i32> = levelSize_0(slot_11, level_4);
    var _S226 : vec2<u32> = T_0.t_0.data_4[slot_11].wrap_1;
    var ix_0 : i32 = i32(floor(fx_0 + 0.5f));
    var iy_0 : i32 = i32(floor(fy_0 + 0.5f));
    var _S227 : bool;
    if((T_0.t_0.data_4[slot_11].wrap_1.x) == u32(2))
    {
        _S227 = (ix_0 >= (_S225.x));
    }
    else
    {
        _S227 = false;
    }
    var ix_1 : i32;
    if(_S227)
    {
        ix_1 = _S225.x - i32(1);
    }
    else
    {
        ix_1 = ix_0;
    }
    if((_S226.y) == u32(2))
    {
        _S227 = (iy_0 >= (_S225.y));
    }
    else
    {
        _S227 = false;
    }
    var iy_1 : i32;
    if(_S227)
    {
        iy_1 = _S225.y - i32(1);
    }
    else
    {
        iy_1 = iy_0;
    }
    var _S228 : vec4<f32> = texel_1(slot_11, level_4, ix_1, iy_1);
    return _S228;
}

fn lerpTexel_0( a_8 : vec4<f32>,  b_6 : vec4<f32>,  t_3 : f32) -> vec4<f32>
{
    return a_8 + (b_6 - a_8) * vec4<f32>(t_3);
}

fn bilinear_0( slot_12 : u32,  level_5 : u32,  fx_1 : f32,  fy_1 : f32) -> vec4<f32>
{
    var _S229 : i32 = i32(floor(fx_1));
    var _S230 : i32 = i32(floor(fy_1));
    var _S231 : f32 = fx_1 - f32(_S229);
    var _S232 : f32 = fy_1 - f32(_S230);
    var _S233 : vec4<f32> = texel_1(slot_12, level_5, _S229, _S230);
    var _S234 : i32 = _S229 + i32(1);
    var _S235 : vec4<f32> = texel_1(slot_12, level_5, _S234, _S230);
    var _S236 : vec4<f32> = lerpTexel_0(_S233, _S235, _S231);
    var _S237 : i32 = _S230 + i32(1);
    var _S238 : vec4<f32> = texel_1(slot_12, level_5, _S229, _S237);
    var _S239 : vec4<f32> = texel_1(slot_12, level_5, _S234, _S237);
    return lerpTexel_0(_S236, lerpTexel_0(_S238, _S239, _S231), _S232);
}

fn at_3( slot_13 : u32,  level_6 : u32,  uv_4 : vec2<f32>,  nearest_0 : bool) -> vec4<f32>
{
    var _S240 : vec2<i32> = levelSize_0(slot_13, level_6);
    var _S241 : i32 = _S240.x;
    var _S242 : f32 = wrapf_0(uv_4.x, T_0.t_0.data_4[slot_13].wrap_1.x, _S241) * f32(_S241) - 0.5f;
    var _S243 : i32 = _S240.y;
    var _S244 : f32 = wrapf_0(uv_4.y, T_0.t_0.data_4[slot_13].wrap_1.y, _S243) * f32(_S243) - 0.5f;
    if(nearest_0)
    {
        var _S245 : vec4<f32> = nearestTexel_0(slot_13, level_6, _S242, _S244);
        return _S245;
    }
    var _S246 : vec4<f32> = bilinear_0(slot_13, level_6, _S242, _S244);
    return _S246;
}

fn sampleTex_0( slot_14 : u32,  uv_5 : vec2<f32>,  dx_1 : vec2<f32>,  dy_1 : vec2<f32>) -> vec4<f32>
{
    if((T_0.t_0.data_4[slot_14].bound_0) == u32(0))
    {
        return vec4<f32>(1.0f);
    }
    var _S247 : f32 = dx_1.x;
    var _S248 : f32 = T_0.t_0.data_4[slot_14].size_0.x;
    var _S249 : f32 = dx_1.y;
    var _S250 : f32 = T_0.t_0.data_4[slot_14].size_0.y;
    var _S251 : f32 = sqrt(_S247 * _S247 * _S248 * _S248 + _S249 * _S249 * _S250 * _S250);
    var _S252 : f32 = dy_1.x;
    var _S253 : f32 = dy_1.y;
    var _S254 : f32 = sqrt(_S252 * _S252 * _S248 * _S248 + _S253 * _S253 * _S250 * _S250);
    var _S255 : f32 = max(_S251, _S254);
    var _S256 : f32 = max(min(_S251, _S254), 1.0f);
    var nearest_1 : bool;
    if((T_0.t_0.data_4[slot_14].mag_1) == u32(3))
    {
        nearest_1 = true;
    }
    else
    {
        nearest_1 = (T_0.t_0.data_4[slot_14].mag_1) == u32(4);
    }
    var low_0 : u32;
    var high_0 : u32;
    var between_0 : f32;
    var taps_0 : i32;
    if(!(_S255 <= 1.0f))
    {
        var taps_1 : i32 = i32(ceil(min(_S255 / _S256, clamp(T_0.t_0.data_4[slot_14].aniso_0, 1.0f, 16.0f))));
        var _S257 : u32 = T_0.t_0.data_4[slot_14].minf_0;
        if((T_0.t_0.data_4[slot_14].minf_0) == u32(5))
        {
            nearest_1 = true;
        }
        else
        {
            nearest_1 = _S257 == u32(6);
        }
        if(nearest_1)
        {
            nearest_1 = true;
        }
        else
        {
            nearest_1 = _S257 == u32(7);
        }
        if(nearest_1)
        {
            nearest_1 = true;
        }
        else
        {
            nearest_1 = _S257 == u32(8);
        }
        var _S258 : bool = _S257 == u32(3);
        var _S259 : bool;
        if(_S258)
        {
            _S259 = true;
        }
        else
        {
            _S259 = _S257 == u32(4);
        }
        if(_S259)
        {
            _S259 = true;
        }
        else
        {
            _S259 = _S257 == u32(6);
        }
        if(_S259)
        {
            _S259 = true;
        }
        else
        {
            _S259 = _S257 == u32(7);
        }
        var _S260 : u32 = T_0.t_0.data_4[slot_14].levels_0 - u32(1);
        if(_S259)
        {
            _S259 = _S260 != u32(0);
        }
        else
        {
            _S259 = false;
        }
        if(_S259)
        {
            var _S261 : f32 = clamp(log2(max(_S255 / f32(taps_1), 1.0f)), 0.0f, f32(_S260));
            if(_S258)
            {
                _S259 = true;
            }
            else
            {
                _S259 = _S257 == u32(6);
            }
            if(_S259)
            {
                var low_1 : u32 = u32(floor(_S261));
                var _S262 : u32 = min(low_1 + u32(1), _S260);
                var _S263 : f32 = _S261 - f32(low_1);
                low_0 = low_1;
                between_0 = _S263;
                high_0 = _S262;
            }
            else
            {
                low_0 = u32(floor(_S261 + 0.5f));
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
    var _S264 : vec2<f32> = select(dy_1, dx_1, (_S251 >= _S254));
    var _S265 : vec4<f32> = vec4<f32>(0.0f);
    var i_6 : i32 = i32(0);
    var r_2 : vec4<f32> = _S265;
    loop
    {
        if((i_6 < taps_0))
        {
        }
        else
        {
            break;
        }
        var _S266 : vec2<f32> = uv_5 + _S264 * vec2<f32>(((f32(i_6) + 0.5f) / f32(taps_0) - 0.5f));
        var c_11 : vec4<f32> = at_3(slot_14, low_0, _S266, nearest_1);
        var c_12 : vec4<f32>;
        if((between_0 > 0.0f))
        {
            var _S267 : vec4<f32> = at_3(slot_14, high_0, _S266, nearest_1);
            c_12 = mix(c_11, _S267, vec4<f32>(between_0));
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
            var _S268 : f32 = previous_0.w;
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
                        al_0 = _S268;
                    }
                }
            }
            r_4 = a1_0 * vec4<f32>(al_0) + a2_0 * vec4<f32>((1.0f - al_0));
        }
    case u32(15):
        {
            var _S269 : f32 = a1_0.w;
            r_4 = vec4<f32>(a1_0.xyz + a2_0.xyz * vec3<f32>(_S269), _S269 * a2_0.w);
        }
    case u32(16):
        {
            var _S270 : f32 = a1_0.w;
            r_4 = vec4<f32>(a1_0.xyz + a2_0.xyz * vec3<f32>((1.0f - _S270)), _S270 * a2_0.w);
        }
    case u32(17):
        {
            var _S271 : f32 = a1_0.w;
            r_4 = vec4<f32>((vec3<f32>(1.0f) - a1_0.xyz) * a2_0.xyz + vec3<f32>(_S271), _S271 * a2_0.w);
        }
    case u32(18):
        {
            var _S272 : vec3<f32> = vec3<f32>(2.0f);
            var _S273 : vec3<f32> = vec3<f32>(1.0f);
            r_4 = vec4<f32>(dot(a1_0.xyz * _S272 - _S273, a2_0.xyz * _S272 - _S273));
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
    var _S274 : f32 = I_0.fogRange_0;
    var _S275 : bool;
    if((I_0.fogType_0) == 0.0f)
    {
        _S275 = true;
    }
    else
    {
        _S275 = (_S274 <= 0.0f);
    }
    if(_S275)
    {
        return c_13;
    }
    if((fogDepth_2 >= 0.0f))
    {
        return mix(c_13, I_0.fogColor_0, vec3<f32>(min(fogDepth_2, 1.0f)));
    }
    var _S276 : f32 = length(posEye_4);
    var f_1 : f32;
    if((_S276 < _S274))
    {
        var _S277 : f32 = _S274 - _S276;
        f_1 = select(_S277 / _S274, exp(- _S276 / _S277), (I_0.fogType_0) == 2.0f);
    }
    else
    {
        f_1 = 0.0f;
    }
    return c_13 * vec3<f32>(f_1) + I_0.fogColor_0 * vec3<f32>((1.0f - f_1));
}

fn mapped_0( slot_15 : u32) -> bool
{
    var _S278 : bool;
    if(!classicSurface)
    {
        _S278 = (T_0.t_0.data_4[slot_15].bound_0) != u32(0);
    }
    else
    {
        _S278 = false;
    }
    return _S278;
}

fn wrapOct_0( p_8 : vec2<f32>) -> vec2<f32>
{
    return (vec2<f32>(1.0f) - abs(p_8.yx)) * select(vec2<f32>(-1.0f), vec2<f32>(1.0f), (p_8 >= vec2<f32>(0.0f)));
}

fn decodeOct_0( p_9 : vec2<f32>) -> vec3<f32>
{
    var _S279 : f32 = 1.0f - abs(p_9.x) - abs(p_9.y);
    return normalize(vec3<f32>(select(p_9, wrapOct_0(p_9), (_S279 < 0.0f)), _S279));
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
    var _S280 : Surface_0;
    _S280.N_0 = N_1;
    _S280.V_0 = V_1;
    _S280.base_0 = base_1;
    _S280.ambient_3 = ambient_4;
    _S280.specCol_0 = specCol_1;
    _S280.expo_0 = expo_1;
    _S280.physical_0 = physical_1;
    _S280.NdV_0 = NdV_1;
    _S280.F0_0 = F0_1;
    _S280.diffColor_0 = diffColor_1;
    _S280.alpha2_0 = alpha2_1;
    return _S280;
}

fn spotAngle_0( axis_0 : vec3<f32>,  fromLight_0 : vec3<f32>,  d_0 : f32) -> f32
{
    var _S281 : f32 = length(axis_0);
    var _S282 : f32 = clamp(dot(axis_0 / vec3<f32>(select(1.0f, _S281, (_S281 > 9.999999960041972e-13f))), fromLight_0) / d_0, -1.0f, 1.0f);
    return atan2(sqrt((1.0f - _S282) * (1.0f + _S282)), _S282);
}

fn resolveLight_0( L_0 : ptr<function, Light_std430_0>,  posEye_5 : vec3<f32>,  Lout_0 : ptr<function, vec3<f32>>,  att_0 : ptr<function, f32>) -> bool
{
    (*att_0) = 0.0f;
    var _S283 : f32 = (*L_0).kind_1;
    if(((*L_0).kind_1) == 0.0f)
    {
        (*Lout_0) = select(vec3<f32>(0.0f), normalize(- (*L_0).dir_0), ((length((*L_0).dir_0)) > 9.999999960041972e-13f));
        (*att_0) = 1.0f;
        return true;
    }
    var _S284 : vec3<f32> = (*L_0).pos_0 - posEye_5;
    var _S285 : f32 = length(_S284);
    (*Lout_0) = select(vec3<f32>(0.0f, 0.0f, 1.0f), _S284 * vec3<f32>((1.0f / _S285)), (_S285 > 9.99999997475242708e-07f));
    var _S286 : mat3x3<f32> = mat3x3<f32>((*L_0).eyeToFalloff_0.data_5[i32(0)][i32(0)], (*L_0).eyeToFalloff_0.data_5[i32(0)][i32(1)], (*L_0).eyeToFalloff_0.data_5[i32(0)][i32(2)], (*L_0).eyeToFalloff_0.data_5[i32(1)][i32(0)], (*L_0).eyeToFalloff_0.data_5[i32(1)][i32(1)], (*L_0).eyeToFalloff_0.data_5[i32(1)][i32(2)], (*L_0).eyeToFalloff_0.data_5[i32(2)][i32(0)], (*L_0).eyeToFalloff_0.data_5[i32(2)][i32(1)], (*L_0).eyeToFalloff_0.data_5[i32(2)][i32(2)]);
    var _S287 : vec3<f32> = (((_S286) * (- _S284)));
    var _S288 : f32 = length(_S287);
    if((_S288 > ((*L_0).radius_0)))
    {
        return false;
    }
    (*att_0) = 1.0f / max((*L_0).atten_0.x + (*L_0).atten_0.y * _S288 + (*L_0).atten_0.z * _S288 * _S288, 1.0f);
    var _S289 : bool;
    if(_S283 == 2.0f)
    {
        _S289 = (_S288 > 0.0f);
    }
    else
    {
        _S289 = false;
    }
    if(_S289)
    {
        var _S290 : f32 = spotAngle_0((((_S286) * ((*L_0).dir_0))), _S287, _S288);
        var _S291 : f32 = (*L_0).cutoff_0;
        if((_S290 >= ((*L_0).cutoff_0)))
        {
            return false;
        }
        var _S292 : f32 = (*L_0).beam_0;
        if((_S290 > ((*L_0).beam_0)))
        {
            _S289 = (_S291 > _S292);
        }
        else
        {
            _S289 = false;
        }
        if(_S289)
        {
            (*att_0) = (*att_0) * ((_S291 - _S290) / (_S291 - _S292));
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
        var _S293 : mat4x4<f32> = mat4x4<f32>(F_0.shadowClip_0.data_3[i_7].data_0[i32(0)][i32(0)], F_0.shadowClip_0.data_3[i_7].data_0[i32(0)][i32(1)], F_0.shadowClip_0.data_3[i_7].data_0[i32(0)][i32(2)], F_0.shadowClip_0.data_3[i_7].data_0[i32(0)][i32(3)], F_0.shadowClip_0.data_3[i_7].data_0[i32(1)][i32(0)], F_0.shadowClip_0.data_3[i_7].data_0[i32(1)][i32(1)], F_0.shadowClip_0.data_3[i_7].data_0[i32(1)][i32(2)], F_0.shadowClip_0.data_3[i_7].data_0[i32(1)][i32(3)], F_0.shadowClip_0.data_3[i_7].data_0[i32(2)][i32(0)], F_0.shadowClip_0.data_3[i_7].data_0[i32(2)][i32(1)], F_0.shadowClip_0.data_3[i_7].data_0[i32(2)][i32(2)], F_0.shadowClip_0.data_3[i_7].data_0[i32(2)][i32(3)], F_0.shadowClip_0.data_3[i_7].data_0[i32(3)][i32(0)], F_0.shadowClip_0.data_3[i_7].data_0[i32(3)][i32(1)], F_0.shadowClip_0.data_3[i_7].data_0[i32(3)][i32(2)], F_0.shadowClip_0.data_3[i_7].data_0[i32(3)][i32(3)]);
        var c_14 : vec4<f32> = (((_S293) * (vec4<f32>(posEye_6, 1.0f))));
        var _S294 : f32 = c_14.w;
        var _S295 : bool;
        if((_S294 > 0.0f))
        {
            _S295 = (all((((abs(c_14.xy)) <= (c_14.ww)))));
        }
        else
        {
            _S295 = false;
        }
        var _S296 : bool;
        if(_S295)
        {
            _S296 = ((c_14.z) >= 0.0f);
        }
        else
        {
            _S296 = false;
        }
        var _S297 : bool;
        if(_S296)
        {
            _S297 = ((c_14.z) <= _S294);
        }
        else
        {
            _S297 = false;
        }
        if(!_S297)
        {
            i_7 = i_7 + u32(1);
            continue;
        }
        var _S298 : f32 = 2.0f * _S294 / (1024.0f * length(vec3<f32>(_S293[i32(0)].x, _S293[i32(1)].x, _S293[i32(2)].x)));
        var _S299 : f32 = length(normalEye_4);
        if((_S299 > 0.5f))
        {
            _S295 = (_S299 < 2.0f);
        }
        else
        {
            _S295 = false;
        }
        var c_15 : vec4<f32>;
        if(_S295)
        {
            var c_16 : vec4<f32> = (((_S293) * (vec4<f32>(posEye_6 + normalEye_4 * vec3<f32>(_S298), 1.0f))));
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
        var _S300 : f32 = c_15.w;
        var _S301 : vec2<i32> = vec2<i32>(i32(0));
        var _S302 : vec2<i32> = vec2<i32>(i32(1023));
        var _S303 : vec2<i32> = clamp(vec2<i32>(floor((vec2<f32>(0.5f) + vec2<f32>(0.5f, -0.5f) * (c_15.xy / vec2<f32>(_S300))) * vec2<f32>(1024.0f))), _S301, _S302);
        var _S304 : f32 = c_15.z / _S300 - 9.5367431640625e-07f;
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
                var _S305 : vec4<i32> = vec4<i32>(clamp(_S303 + vec2<i32>(dx_2, dy_2), _S301, _S302), i32(i_7), i32(0));
                if((_S304 > (textureLoad((shadowDepth_0), ((_S305)).xy, i32(((_S305)).z), ((_S305)).w))))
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
        var _S306 : f32 = max(dot(S_0.N_0, L_1), 0.0f);
        var _S307 : bool;
        if((_S306 <= 0.0f))
        {
            _S307 = true;
        }
        else
        {
            _S307 = ((S_0.NdV_0) <= 0.0f);
        }
        if(_S307)
        {
            return r_5;
        }
        var _S308 : vec3<f32> = L_1 + S_0.V_0;
        var _S309 : f32 = length(_S308);
        var _S310 : vec3<f32> = select(vec3<f32>(0.0f), _S308 / vec3<f32>(_S309), (_S309 > 9.999999960041972e-13f));
        var _S311 : f32 = max(dot(S_0.N_0, _S310), 0.0f);
        var _S312 : f32 = _S311 * _S311 * (S_0.alpha2_0 - 1.0f) + 1.0f;
        var _S313 : f32 = S_0.NdV_0;
        var _S314 : f32 = 1.0f - S_0.alpha2_0;
        var _S315 : f32 = 1.0f - max(dot(S_0.V_0, _S310), 0.0f);
        var _S316 : f32 = _S315 * _S315 * _S315 * _S315 * _S315;
        return r_5 + (S_0.diffColor_0 * vec3<f32>((0.95999997854232788f * (1.0f - _S316) / 3.1415927410125732f)) + vec3<f32>((S_0.alpha2_0 / (3.1415927410125732f * _S312 * _S312) * (0.5f / max(_S306 * sqrt(_S313 * _S313 * _S314 + S_0.alpha2_0) + S_0.NdV_0 * sqrt(_S306 * _S306 * _S314 + S_0.alpha2_0), 9.9999997473787516e-06f)))) * (S_0.F0_0 + (vec3<f32>(1.0f) - S_0.F0_0) * vec3<f32>(_S316))) * direct_1 * vec3<f32>(_S306);
    }
    var _S317 : vec3<f32> = L_1 + S_0.V_0;
    var _S318 : f32 = length(_S317);
    return S_0.ambient_3 * amb_0 + S_0.base_0 * direct_1 * vec3<f32>(max(dot(S_0.N_0, L_1), 0.0f)) + S_0.specCol_0 * direct_1 * vec3<f32>(select(1.0f, pow(select(0.0f, max(dot(S_0.N_0, _S317) / _S318, 0.0f), (_S318 > 9.99999997475242708e-07f)), S_0.expo_0), ((S_0.expo_0) > 0.0f)));
}

fn shBasis_0( d_1 : vec3<f32>,  _S319 : ptr<function, array<f32, i32(9)>>)
{
    var _S320 : f32 = d_1.y;
    var _S321 : f32 = 0.48860299587249756f * _S320;
    var _S322 : f32 = d_1.z;
    var _S323 : f32 = 0.48860299587249756f * _S322;
    var _S324 : f32 = d_1.x;
    var _S325 : f32 = 0.48860299587249756f * _S324;
    var _S326 : f32 = 1.0925480127334595f * _S324;
    var _S327 : f32 = _S326 * _S320;
    var _S328 : f32 = 1.0925480127334595f * _S320 * _S322;
    var _S329 : f32 = 0.31539198756217957f * (3.0f * _S322 * _S322 - 1.0f);
    var _S330 : f32 = _S326 * _S322;
    var _S331 : f32 = 0.54627400636672974f * (_S324 * _S324 - _S320 * _S320);
    (*_S319)[i32(0)] = 0.28209498524665833f;
    (*_S319)[i32(1)] = _S321;
    (*_S319)[i32(2)] = _S323;
    (*_S319)[i32(3)] = _S325;
    (*_S319)[i32(4)] = _S327;
    (*_S319)[i32(5)] = _S328;
    (*_S319)[i32(6)] = _S329;
    (*_S319)[i32(7)] = _S330;
    (*_S319)[i32(8)] = _S331;
    return;
}

fn irradiance_0( i_8 : u32,  direction_0 : vec3<f32>) -> vec3<f32>
{
    var _S332 : f32 = length(direction_0);
    var _S333 : vec3<f32> = vec3<f32>(0.0f);
    var _S334 : array<f32, i32(9)>;
    shBasis_0(select(_S333, direction_0 / vec3<f32>(_S332), (_S332 > 9.999999960041972e-13f)), &(_S334));
    var _S335 : array<f32, i32(9)> = _S334;
    var k_3 : u32 = u32(0);
    var e_0 : vec3<f32> = _S333;
    loop
    {
        if((k_3 < u32(9)))
        {
        }
        else
        {
            break;
        }
        var e_1 : vec3<f32> = e_0 + environment_0[i_8].sh_0[k_3].xyz * vec3<f32>(_S335[k_3]);
        k_3 = k_3 + u32(1);
        e_0 = e_1;
    }
    return max(e_0, _S333);
}

fn envTexel_0( p_10 : vec2<i32>,  layer_2 : i32,  physical_2 : bool) -> vec3<f32>
{
    var _S336 : vec4<i32> = vec4<i32>(p_10, layer_2, i32(0));
    var _S337 : vec4<f32> = (textureLoad((specularAtlas_0), ((_S336)).xy, i32(((_S336)).z), ((_S336)).w));
    return select(_S337.xyz, decode_0(_S337).xyz, physical_2);
}

fn envSpecular_0( i_9 : u32,  direction_1 : vec3<f32>,  physical_3 : bool) -> vec3<f32>
{
    if((all((direction_1 == vec3<f32>(0.0f)))))
    {
        return vec3<f32>(1.0f);
    }
    var _S338 : CubeLookup_0 = cubeFaceUv_0(direction_1);
    var _S339 : vec2<i32> = vec2<i32>(environment_0[i_9].faceSize_0[_S338.face_0]);
    if((_S339.x) == i32(0))
    {
        return vec3<f32>(1.0f);
    }
    var _S340 : vec2<f32> = vec2<f32>(_S339);
    var _S341 : vec2<f32> = vec2<f32>(0.5f) / _S340;
    var _S342 : vec2<f32> = vec2<f32>(0.5f);
    var _S343 : vec2<f32> = clamp(_S338.uv_0, _S341, vec2<f32>(1.0f) - _S341) * _S340 - _S342;
    var _S344 : vec2<i32> = vec2<i32>(i32(0), i32(environment_0[i_9].region_1.x));
    var _S345 : i32 = i32(environment_0[i_9].region_1.y + _S338.face_0);
    if((((environment_0[i_9].nearestMask_0) & (((u32(1) << ((_S338.face_0))))))) != u32(0))
    {
        return envTexel_0(vec2<i32>(floor(_S343 + _S342)) + _S344, _S345, physical_3);
    }
    var _S346 : vec2<i32> = vec2<i32>(floor(_S343));
    var _S347 : vec2<i32> = max(_S346, vec2<i32>(i32(0))) + _S344;
    var _S348 : vec2<i32> = vec2<i32>(i32(1));
    var _S349 : vec2<i32> = min(_S346 + _S348, _S339 - _S348) + _S344;
    var _S350 : vec2<f32> = fract(_S343);
    var _S351 : vec3<f32> = envTexel_0(_S347, _S345, physical_3);
    var _S352 : vec3<f32> = envTexel_0(vec2<i32>(_S347.x, _S349.y), _S345, physical_3);
    var _S353 : vec3<f32> = vec3<f32>(_S350.x);
    var _S354 : vec3<f32> = _S351 + (envTexel_0(vec2<i32>(_S349.x, _S347.y), _S345, physical_3) - _S351) * _S353;
    return _S354 + (_S352 + (envTexel_0(_S349, _S345, physical_3) - _S352) * _S353 - _S354) * vec3<f32>(_S350.y);
}

fn envBRDF_0( F0_2 : vec3<f32>,  roughness_1 : f32,  NdV_2 : f32) -> vec3<f32>
{
    var _S355 : vec4<f32> = vec4<f32>(-1.0f, -0.027499999850988388f, -0.57200002670288086f, 0.02199999988079071f) * vec4<f32>(roughness_1) + vec4<f32>(1.0f, 0.042500000447034836f, 1.0399999618530273f, -0.039999999105930328f);
    var _S356 : f32 = _S355.x;
    var _S357 : f32 = min(_S356 * _S356, exp2(-9.2799997329711914f * NdV_2)) * _S356 + _S355.y;
    return F0_2 * vec3<f32>((-1.0399999618530273f * _S357 + _S355.z)) + vec3<f32>((1.0399999618530273f * _S357 + _S355.w));
}

fn linearToSrgbUnbounded_0( c_17 : vec3<f32>) -> vec3<f32>
{
    return select(vec3<f32>(1.0549999475479126f) * pow(c_17, vec3<f32>(0.4166666567325592f)) - vec3<f32>(0.054999999701976776f), c_17 * vec3<f32>(12.920000076293945f), (c_17 < vec3<f32>(0.0031308000907301903f)));
}

fn environmentTerm_0( i_10 : u32,  S_1 : Surface_0,  roughness_2 : f32,  N_2 : vec3<f32>,  R_0 : vec3<f32>) -> vec3<f32>
{
    var _S358 : mat3x3<f32> = transpose(mat3x3<f32>(environment_0[i_10].environmentToWorld_0.data_5[i32(0)][i32(0)], environment_0[i_10].environmentToWorld_0.data_5[i32(0)][i32(1)], environment_0[i_10].environmentToWorld_0.data_5[i32(0)][i32(2)], environment_0[i_10].environmentToWorld_0.data_5[i32(1)][i32(0)], environment_0[i_10].environmentToWorld_0.data_5[i32(1)][i32(1)], environment_0[i_10].environmentToWorld_0.data_5[i32(1)][i32(2)], environment_0[i_10].environmentToWorld_0.data_5[i32(2)][i32(0)], environment_0[i_10].environmentToWorld_0.data_5[i32(2)][i32(1)], environment_0[i_10].environmentToWorld_0.data_5[i32(2)][i32(2)]));
    var _S359 : vec3<f32> = (((_S358) * (R_0)));
    var _S360 : bool = (environment_0[i_10].diffuseWorld_0) != u32(0);
    var _S361 : vec3<f32> = irradiance_0(i_10, select((((_S358) * (N_2))), N_2, _S360));
    var _S362 : bool = (environment_0[i_10].hasSpecular_0) != u32(0);
    var _S363 : vec3<f32> = vec3<f32>(0.0f);
    var specular_1 : vec3<f32>;
    if(_S362)
    {
        specular_1 = envSpecular_0(i_10, select(_S359, R_0, (environment_0[i_10].specularWorld_0) != u32(0)), S_1.physical_0);
    }
    else
    {
        specular_1 = _S363;
    }
    var _S364 : vec3<f32> = environment_0[i_10].direct_0;
    var _S365 : vec3<f32> = environment_0[i_10].ambient_2;
    if(S_1.physical_0)
    {
        var radiance_0 : vec3<f32> = irradiance_0(i_10, select(_S359, R_0, _S360));
        var radiance_1 : vec3<f32>;
        if(_S362)
        {
            radiance_1 = specular_1 + (radiance_0 - specular_1) * vec3<f32>(roughness_2);
        }
        else
        {
            radiance_1 = radiance_0;
        }
        return S_1.diffColor_0 * _S365 + (S_1.diffColor_0 * vec3<f32>((1.0f - envBRDF_0(vec3<f32>(0.039999999105930328f), roughness_2, S_1.NdV_0).x)) * _S361 + radiance_1 * envBRDF_0(S_1.F0_0, roughness_2, S_1.NdV_0)) * _S364;
    }
    return S_1.ambient_3 * _S365 + S_1.base_0 * linearToSrgbUnbounded_0(_S361) * _S364 + S_1.specCol_0 * specular_1 * _S364;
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

fn projTexel_0( _S366 : u32,  _S367 : i32,  _S368 : i32) -> vec4<f32>
{
    var _S369 : vec4<f32> = F_0.projectors_0.data_1[_S366].region_0;
    var _S370 : vec2<i32> = vec2<i32>(F_0.projectors_0.data_1[_S366].region_0.yz);
    var _S371 : vec2<u32> = F_0.projectors_0.data_1[_S366].wrap_0;
    var _S372 : i32 = wrapIndex_0(_S367, _S370.x, F_0.projectors_0.data_1[_S366].wrap_0.x);
    var _S373 : i32 = wrapIndex_0(_S368, _S370.y, _S371.y);
    var _S374 : bool;
    if((_S372 < i32(0)))
    {
        _S374 = true;
    }
    else
    {
        _S374 = (_S373 < i32(0));
    }
    if(_S374)
    {
        return F_0.projectors_0.data_1[_S366].border_0;
    }
    var _S375 : vec3<i32> = vec3<i32>(vec2<i32>(_S372, _S373 + i32(_S369.x)), i32(0));
    return (textureLoad((projectorAtlas_0), ((_S375)).xy, ((_S375)).z));
}

fn projected_0( _S376 : u32,  _S377 : vec3<f32>,  _S378 : ptr<function, vec3<f32>>) -> bool
{
    var _S379 : vec4<f32> = (((mat4x4<f32>(F_0.projectors_0.data_1[_S376].view_0.data_0[i32(0)][i32(0)], F_0.projectors_0.data_1[_S376].view_0.data_0[i32(0)][i32(1)], F_0.projectors_0.data_1[_S376].view_0.data_0[i32(0)][i32(2)], F_0.projectors_0.data_1[_S376].view_0.data_0[i32(0)][i32(3)], F_0.projectors_0.data_1[_S376].view_0.data_0[i32(1)][i32(0)], F_0.projectors_0.data_1[_S376].view_0.data_0[i32(1)][i32(1)], F_0.projectors_0.data_1[_S376].view_0.data_0[i32(1)][i32(2)], F_0.projectors_0.data_1[_S376].view_0.data_0[i32(1)][i32(3)], F_0.projectors_0.data_1[_S376].view_0.data_0[i32(2)][i32(0)], F_0.projectors_0.data_1[_S376].view_0.data_0[i32(2)][i32(1)], F_0.projectors_0.data_1[_S376].view_0.data_0[i32(2)][i32(2)], F_0.projectors_0.data_1[_S376].view_0.data_0[i32(2)][i32(3)], F_0.projectors_0.data_1[_S376].view_0.data_0[i32(3)][i32(0)], F_0.projectors_0.data_1[_S376].view_0.data_0[i32(3)][i32(1)], F_0.projectors_0.data_1[_S376].view_0.data_0[i32(3)][i32(2)], F_0.projectors_0.data_1[_S376].view_0.data_0[i32(3)][i32(3)])) * (vec4<f32>(_S377, 1.0f))));
    var _S380 : f32 = - _S379.z;
    if(select((_S380 <= 0.0f), (_S380 < 0.0f), (F_0.projectors_0.data_1[_S376].parallel_0) != u32(0)))
    {
        return false;
    }
    var _S381 : f32 = F_0.projectors_0.data_1[_S376].near_0;
    var _S382 : bool;
    if(((F_0.projectors_0.data_1[_S376].near_0) > 0.0f))
    {
        _S382 = (_S380 < _S381);
    }
    else
    {
        _S382 = false;
    }
    if(_S382)
    {
        return false;
    }
    var _S383 : f32 = F_0.projectors_0.data_1[_S376].far_0;
    if(((F_0.projectors_0.data_1[_S376].far_0) > 0.0f))
    {
        _S382 = (_S380 > _S383);
    }
    else
    {
        _S382 = false;
    }
    if(_S382)
    {
        return false;
    }
    var _S384 : vec4<f32> = (((mat4x4<f32>(F_0.projectors_0.data_1[_S376].proj_0.data_0[i32(0)][i32(0)], F_0.projectors_0.data_1[_S376].proj_0.data_0[i32(0)][i32(1)], F_0.projectors_0.data_1[_S376].proj_0.data_0[i32(0)][i32(2)], F_0.projectors_0.data_1[_S376].proj_0.data_0[i32(0)][i32(3)], F_0.projectors_0.data_1[_S376].proj_0.data_0[i32(1)][i32(0)], F_0.projectors_0.data_1[_S376].proj_0.data_0[i32(1)][i32(1)], F_0.projectors_0.data_1[_S376].proj_0.data_0[i32(1)][i32(2)], F_0.projectors_0.data_1[_S376].proj_0.data_0[i32(1)][i32(3)], F_0.projectors_0.data_1[_S376].proj_0.data_0[i32(2)][i32(0)], F_0.projectors_0.data_1[_S376].proj_0.data_0[i32(2)][i32(1)], F_0.projectors_0.data_1[_S376].proj_0.data_0[i32(2)][i32(2)], F_0.projectors_0.data_1[_S376].proj_0.data_0[i32(2)][i32(3)], F_0.projectors_0.data_1[_S376].proj_0.data_0[i32(3)][i32(0)], F_0.projectors_0.data_1[_S376].proj_0.data_0[i32(3)][i32(1)], F_0.projectors_0.data_1[_S376].proj_0.data_0[i32(3)][i32(2)], F_0.projectors_0.data_1[_S376].proj_0.data_0[i32(3)][i32(3)])) * (_S379)));
    var _S385 : f32 = _S384.w;
    if((_S385 <= 0.0f))
    {
        _S382 = true;
    }
    else
    {
        _S382 = ((_S384.x) < (- _S385));
    }
    if(_S382)
    {
        _S382 = true;
    }
    else
    {
        _S382 = ((_S384.x) > _S385);
    }
    if(_S382)
    {
        _S382 = true;
    }
    else
    {
        _S382 = ((_S384.y) < (- _S385));
    }
    if(_S382)
    {
        _S382 = true;
    }
    else
    {
        _S382 = ((_S384.y) > _S385);
    }
    if(_S382)
    {
        return false;
    }
    var _S386 : vec4<f32> = F_0.projectors_0.data_1[_S376].region_0;
    if((F_0.projectors_0.data_1[_S376].region_0.w) == 0.0f)
    {
        (*_S378) = vec3<f32>(1.0f);
        return true;
    }
    var _S387 : vec2<f32> = _S384.xy / vec2<f32>(_S385) * vec2<f32>(0.5f) + vec2<f32>(0.5f);
    var _S388 : vec2<i32> = vec2<i32>(_S386.yz);
    var _S389 : u32 = F_0.projectors_0.data_1[_S376].wrap_0.x;
    var _S390 : i32 = _S388.x;
    var _S391 : f32 = wrapf_0(_S387.x, _S389, _S390) * f32(_S390) - 0.5f;
    var _S392 : u32 = F_0.projectors_0.data_1[_S376].wrap_0.y;
    var _S393 : i32 = _S388.y;
    var _S394 : f32 = wrapf_0(_S387.y, _S392, _S393) * f32(_S393) - 0.5f;
    var _S395 : u32 = F_0.projectors_0.data_1[_S376].mag_0;
    if((F_0.projectors_0.data_1[_S376].mag_0) == u32(3))
    {
        _S382 = true;
    }
    else
    {
        _S382 = _S395 == u32(4);
    }
    var t_4 : vec4<f32>;
    if(_S382)
    {
        var ix_2 : i32 = i32(floor(_S391 + 0.5f));
        var iy_2 : i32 = i32(floor(_S394 + 0.5f));
        if(_S389 == u32(2))
        {
            _S382 = (ix_2 >= _S390);
        }
        else
        {
            _S382 = false;
        }
        var ix_3 : i32;
        if(_S382)
        {
            ix_3 = _S390 - i32(1);
        }
        else
        {
            ix_3 = ix_2;
        }
        if(_S392 == u32(2))
        {
            _S382 = (iy_2 >= _S393);
        }
        else
        {
            _S382 = false;
        }
        var iy_3 : i32;
        if(_S382)
        {
            iy_3 = _S393 - i32(1);
        }
        else
        {
            iy_3 = iy_2;
        }
        var _S396 : vec4<f32> = projTexel_0(_S376, ix_3, iy_3);
        t_4 = _S396;
    }
    else
    {
        var _S397 : i32 = i32(floor(_S391));
        var _S398 : i32 = i32(floor(_S394));
        var _S399 : f32 = _S391 - f32(_S397);
        var _S400 : f32 = _S394 - f32(_S398);
        var _S401 : vec4<f32> = projTexel_0(_S376, _S397, _S398);
        var _S402 : i32 = _S397 + i32(1);
        var _S403 : vec4<f32> = projTexel_0(_S376, _S402, _S398);
        var _S404 : vec4<f32> = vec4<f32>(_S399);
        var _S405 : vec4<f32> = mix(_S401, _S403, _S404);
        var _S406 : i32 = _S398 + i32(1);
        var _S407 : vec4<f32> = projTexel_0(_S376, _S397, _S406);
        var _S408 : vec4<f32> = projTexel_0(_S376, _S402, _S406);
        t_4 = mix(_S405, mix(_S407, _S408, _S404), vec4<f32>(_S400));
    }
    (*_S378) = t_4.xyz * vec3<f32>(t_4.w);
    return true;
}

fn elements_0() -> u32
{
    var _S409 : vec2<u32> = vec2<u32>(arrayLength(&projectorNodes_0), 48);
    return _S409.x;
}

fn projectorVisibility_0( _S410 : u32,  _S411 : vec3<f32>,  _S412 : vec3<f32>,  _S413 : f32) -> f32
{
    var _S414 : vec3<f32> = _S411 * vec3<f32>(F_0.projectors_0.data_1[_S410].inverseScale_0) + _S412 * vec3<f32>(9.9999997473787516e-06f);
    var _S415 : f32 = _S413 * F_0.projectors_0.data_1[_S410].inverseScale_0 - 9.9999997473787516e-06f;
    var _S416 : vec3<f32> = vec3<f32>(9.99999968265522539e-21f);
    var _S417 : vec3<f32> = vec3<f32>(1.0f) / select(_S412, _S416, ((abs(_S412)) < _S416));
    var _S418 : u32 = elements_0();
    var i_11 : u32 = u32(0);
    loop
    {
        if((i_11 < _S418))
        {
        }
        else
        {
            break;
        }
        var _S419 : ProjectorNode_std430_0 = projectorNodes_0[i_11];
        var _S420 : u32 = i_11 + u32(1);
        var _S421 : bool;
        var _S422 : bool;
        if((_S419.skip_0) != u32(0))
        {
            var _S423 : vec3<f32> = (_S419.a_0 - _S414) * _S417;
            var _S424 : vec3<f32> = (_S419.b_0 - _S414) * _S417;
            var _S425 : vec3<f32> = min(_S423, _S424);
            var _S426 : vec3<f32> = max(_S423, _S424);
            var _S427 : f32 = max(max(_S425.x, _S425.y), _S425.z);
            var _S428 : f32 = min(min(_S426.x, _S426.y), _S426.z);
            if((_S427 <= _S428))
            {
                _S421 = (_S428 >= 0.0f);
            }
            else
            {
                _S421 = false;
            }
            if(_S421)
            {
                if((F_0.projectors_0.data_1[_S410].parallel_0) != u32(0))
                {
                    _S422 = true;
                }
                else
                {
                    _S422 = (_S427 <= _S415);
                }
            }
            else
            {
                _S422 = false;
            }
            var i_12 : u32;
            if(!_S422)
            {
                i_12 = _S419.skip_0;
            }
            else
            {
                i_12 = _S420;
            }
            i_11 = i_12;
            continue;
        }
        var _S429 : vec3<f32> = _S419.b_0 - _S419.a_0;
        var _S430 : vec3<f32> = _S419.c_0 - _S419.a_0;
        var _S431 : vec3<f32> = cross(_S412, _S430);
        var _S432 : f32 = dot(_S429, _S431);
        if(((abs(_S432)) <= (8.88178419700125232e-16f * dot(abs(_S429), abs(_S431)))))
        {
            i_11 = _S420;
            continue;
        }
        var _S433 : vec3<f32> = _S414 - _S419.a_0;
        var _S434 : vec3<f32> = cross(_S433, _S429);
        var _S435 : f32 = dot(_S433, _S431) / _S432;
        var _S436 : f32 = dot(_S412, _S434) / _S432;
        var _S437 : f32 = dot(_S430, _S434) / _S432;
        if((_S435 >= 0.0f))
        {
            _S421 = (_S436 >= 0.0f);
        }
        else
        {
            _S421 = false;
        }
        if(_S421)
        {
            _S422 = ((_S435 + _S436) <= 1.0f);
        }
        else
        {
            _S422 = false;
        }
        var _S438 : bool;
        if(_S422)
        {
            _S438 = (_S437 > 9.9999997473787516e-06f);
        }
        else
        {
            _S438 = false;
        }
        var _S439 : bool;
        if(_S438)
        {
            if((F_0.projectors_0.data_1[_S410].parallel_0) != u32(0))
            {
                _S439 = true;
            }
            else
            {
                _S439 = (_S437 < _S415);
            }
        }
        else
        {
            _S439 = false;
        }
        if(_S439)
        {
            return 1.0f - F_0.projectors_0.data_1[_S410].shadowIntensity_0;
        }
        i_11 = _S420;
    }
    return 1.0f;
}

fn surfaceColor_0( v_3 : VOut_0,  front_2 : bool,  sprite_0 : bool) -> vec4<f32>
{
    var _S440 : bool;
    var _S441 : bool;
    var d_2 : vec3<f32>;
    var i_13 : u32;
    var _S442 : VOut_0 = v_3;
    var _S443 : bool;
    if(shadowPass)
    {
        _S443 = (I_0.alphaMode_0) != u32(2);
    }
    else
    {
        _S443 = false;
    }
    if(_S443)
    {
        return vec4<f32>(0.0f);
    }
    if((((I_0.coords3_0) & (u32(32)))) != u32(0))
    {
        var _S444 : vec4<f32> = select(vec4<f32>(1.0f), _S442.weights_0, (_S442.weights_0) != vec4<f32>(0.0f));
        _S442.uv01_0 = _S442.uv01_0 / _S444.xxyy;
        _S442.uv23_0 = _S442.uv23_0 / _S444.zzww;
        var _S445 : vec3<f32> = _S442.tc3aFog_0.xyz / vec3<f32>(_S444.x);
        _S442.tc3aFog_0.x = _S445.x;
        _S442.tc3aFog_0.y = _S445.y;
        _S442.tc3aFog_0.z = _S445.z;
        _S442.tc3b_0 = _S442.tc3b_0 / vec3<f32>(_S444.y);
        _S442.tc3c_0 = _S442.tc3c_0 / vec3<f32>(_S444.z);
        _S442.tc3d_0 = _S442.tc3d_0 / vec3<f32>(_S444.w);
    }
    var _S446 : vec4<f32> = dpdxFine(_S442.uv01_0);
    var _S447 : vec4<f32> = dpdyFine(_S442.uv01_0);
    var _S448 : vec4<f32> = dpdxFine(_S442.uv23_0);
    var _S449 : vec4<f32> = dpdyFine(_S442.uv23_0);
    var _S450 : vec3<f32> = dpdxFine(_S442.posEye_0);
    var _S451 : vec3<f32> = dpdyFine(_S442.posEye_0);
    var _S452 : vec2<f32> = _S442.uv01_0.zw;
    var _S453 : vec2<f32> = _S442.uv23_0.xy;
    var _S454 : vec2<f32> = _S442.uv23_0.zw;
    var uvs_0 : array<vec2<f32>, i32(4)>;
    uvs_0[i32(0)] = _S442.uv01_0.xy;
    uvs_0[i32(1)] = _S452;
    uvs_0[i32(2)] = _S453;
    uvs_0[i32(3)] = _S454;
    var _S455 : vec2<f32> = _S446.zw;
    var _S456 : vec2<f32> = _S448.xy;
    var _S457 : vec2<f32> = _S448.zw;
    var dxs_0 : array<vec2<f32>, i32(4)>;
    dxs_0[i32(0)] = _S446.xy;
    dxs_0[i32(1)] = _S455;
    dxs_0[i32(2)] = _S456;
    dxs_0[i32(3)] = _S457;
    var _S458 : vec2<f32> = _S447.zw;
    var _S459 : vec2<f32> = _S449.xy;
    var _S460 : vec2<f32> = _S449.zw;
    var dys_0 : array<vec2<f32>, i32(4)>;
    dys_0[i32(0)] = _S447.xy;
    dys_0[i32(1)] = _S458;
    dys_0[i32(2)] = _S459;
    dys_0[i32(3)] = _S460;
    var k_4 : u32;
    if(sprite_0)
    {
        var _S461 : vec2<f32> = vec2<f32>(_S442.clip_1.x, f32(I_0.framebufferHeight_0) - _S442.clip_1.y);
        var _S462 : f32 = _S442.uv01_0.z;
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
            uvs_0[k_4] = (_S461 - _S442.uv01_0.xy) * vec2<f32>(_S462);
            dxs_0[k_4] = vec2<f32>(_S462, 0.0f);
            dys_0[k_4] = vec2<f32>(0.0f, _S462);
            k_4 = k_4 + u32(1);
        }
    }
    var _S463 : vec3<f32> = dpdxFine(_S442.normalEye_0);
    var _S464 : vec3<f32> = dpdyFine(_S442.normalEye_0);
    var _S465 : vec3<f32> = dpdxFine(_S442.posLocal_0);
    var _S466 : vec3<f32> = dpdyFine(_S442.posLocal_0);
    var _S467 : vec3<f32> = dpdxFine(_S442.normalLocal_0);
    var _S468 : vec3<f32> = dpdyFine(_S442.normalLocal_0);
    var _S469 : mat3x3<f32> = transpose(mat3x3<f32>(F_0.view_1.data_0[i32(0)].xyz, F_0.view_1.data_0[i32(1)].xyz, F_0.view_1.data_0[i32(2)].xyz));
    var eyeToWorld_1 : mat3x3<f32>;
    if(shadowPass)
    {
        eyeToWorld_1 = mat3x3<f32>(F_0.eyeToWorld_0.data_2[i32(0)][i32(0)], F_0.eyeToWorld_0.data_2[i32(0)][i32(1)], F_0.eyeToWorld_0.data_2[i32(0)][i32(2)], F_0.eyeToWorld_0.data_2[i32(1)][i32(0)], F_0.eyeToWorld_0.data_2[i32(1)][i32(1)], F_0.eyeToWorld_0.data_2[i32(1)][i32(2)], F_0.eyeToWorld_0.data_2[i32(2)][i32(0)], F_0.eyeToWorld_0.data_2[i32(2)][i32(1)], F_0.eyeToWorld_0.data_2[i32(2)][i32(2)]);
    }
    else
    {
        eyeToWorld_1 = _S469;
    }
    var _S470 : array<vec3<f32>, i32(4)> = array<vec3<f32>, i32(4)>( _S442.tc3aFog_0.xyz, _S442.tc3b_0, _S442.tc3c_0, _S442.tc3d_0 );
    var _S471 : vec4<f32> = vec4<f32>(0.0f);
    var texels_0 : array<vec4<f32>, i32(10)>;
    texels_0[i32(0)] = _S471;
    texels_0[i32(1)] = _S471;
    texels_0[i32(2)] = _S471;
    texels_0[i32(3)] = _S471;
    texels_0[i32(4)] = _S471;
    texels_0[i32(5)] = _S471;
    texels_0[i32(6)] = _S471;
    texels_0[i32(7)] = _S471;
    texels_0[i32(8)] = _S471;
    texels_0[i32(9)] = _S471;
    var _S472 : u32 = min(T_0.t_0.data_4[i32(4)].channel_0, u32(3));
    var duvx_0 : vec2<f32> = dxs_0[_S472];
    var duvy_0 : vec2<f32> = dys_0[_S472];
    k_4 = u32(0);
    loop
    {
        if(!classicSurface)
        {
            _S443 = (k_4 < u32(10));
        }
        else
        {
            _S443 = false;
        }
        if(_S443)
        {
        }
        else
        {
            break;
        }
        var _S473 : u32 = k_4;
        var _S474 : u32 = min(T_0.t_0.data_4[_S473].channel_0, u32(3));
        var _S475 : u32 = T_0.t_0.data_4[_S473].genMode_0;
        var _S476 : bool = (((((I_0.coords3_0) >> (_S474))) & (u32(1)))) != u32(0);
        if(!plainTextures)
        {
            _S440 = (T_0.t_0.data_4[_S473].kind_0) == u32(1);
        }
        else
        {
            _S440 = false;
        }
        var duvx_1 : vec2<f32>;
        var duvy_1 : vec2<f32>;
        if(_S440)
        {
            if(_S475 != u32(0))
            {
                var d_3 : vec3<f32> = genVec_0(_S475, k_4, _S442.posEye_0, _S442.normalEye_0, _S442.posLocal_0, _S442.normalLocal_0, front_2);
                if(eyeSpaceGen_0(_S475))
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
                if(_S476)
                {
                    d_2 = _S470[_S474];
                }
                else
                {
                    d_2 = (((eyeToWorld_1) * (genVec_0(u32(4), k_4, _S442.posEye_0, _S442.normalEye_0, _S442.posLocal_0, _S442.normalLocal_0, front_2))));
                }
            }
            var _S477 : vec4<f32> = (((mat4x4<f32>(T_0.t_0.data_4[_S473].m3d_0.data_0[i32(0)][i32(0)], T_0.t_0.data_4[_S473].m3d_0.data_0[i32(0)][i32(1)], T_0.t_0.data_4[_S473].m3d_0.data_0[i32(0)][i32(2)], T_0.t_0.data_4[_S473].m3d_0.data_0[i32(0)][i32(3)], T_0.t_0.data_4[_S473].m3d_0.data_0[i32(1)][i32(0)], T_0.t_0.data_4[_S473].m3d_0.data_0[i32(1)][i32(1)], T_0.t_0.data_4[_S473].m3d_0.data_0[i32(1)][i32(2)], T_0.t_0.data_4[_S473].m3d_0.data_0[i32(1)][i32(3)], T_0.t_0.data_4[_S473].m3d_0.data_0[i32(2)][i32(0)], T_0.t_0.data_4[_S473].m3d_0.data_0[i32(2)][i32(1)], T_0.t_0.data_4[_S473].m3d_0.data_0[i32(2)][i32(2)], T_0.t_0.data_4[_S473].m3d_0.data_0[i32(2)][i32(3)], T_0.t_0.data_4[_S473].m3d_0.data_0[i32(3)][i32(0)], T_0.t_0.data_4[_S473].m3d_0.data_0[i32(3)][i32(1)], T_0.t_0.data_4[_S473].m3d_0.data_0[i32(3)][i32(2)], T_0.t_0.data_4[_S473].m3d_0.data_0[i32(3)][i32(3)])) * (vec4<f32>(d_2, 1.0f))));
            var _S478 : f32 = _S477.w;
            texels_0[k_4] = sampleCube_0(k_4, _S477.xyz / vec3<f32>(select(1.0f, _S478, _S478 != 0.0f)));
            duvx_1 = duvx_0;
            duvy_1 = duvy_0;
        }
        else
        {
            if(!plainTextures)
            {
                _S441 = (T_0.t_0.data_4[_S473].kind_0) == u32(2);
            }
            else
            {
                _S441 = false;
            }
            var _S479 : bool;
            if(_S441)
            {
                var _S480 : vec3<f32> = vec3<f32>(uvs_0[_S474], 0.0f);
                if(_S476)
                {
                    _S479 = true;
                }
                else
                {
                    _S479 = (I_0.coords3_0) == u32(16);
                }
                if(_S479)
                {
                    d_2 = _S470[_S474];
                }
                else
                {
                    if(_S475 != u32(0))
                    {
                        d_2 = vec3<f32>(genUv_0(k_4, _S442.posEye_0, _S442.normalEye_0, _S442.posLocal_0, _S442.normalLocal_0, front_2), 0.0f);
                    }
                    else
                    {
                        d_2 = _S480;
                    }
                }
                var _S481 : u32 = k_4;
                var _S482 : vec4<f32> = sample3D_0(k_4, d_2);
                texels_0[_S481] = _S482;
                duvx_1 = duvx_0;
                duvy_1 = duvy_0;
            }
            else
            {
                var _S483 : vec2<f32> = uvs_0[_S474];
                var ux_0 : vec2<f32> = dxs_0[_S474];
                var uy_0 : vec2<f32> = dys_0[_S474];
                var uv_6 : vec2<f32>;
                var ux_1 : vec2<f32>;
                var uy_1 : vec2<f32>;
                if(sprite_0)
                {
                    var uv_7 : vec2<f32> = transformUv_0(k_4, uvs_0[_S474]);
                    var _S484 : vec2<f32> = transformUv_0(k_4, uvs_0[_S474] + ux_0) - uv_7;
                    var _S485 : vec2<f32> = transformUv_0(k_4, uvs_0[_S474] + uy_0) - uv_7;
                    uv_6 = uv_7;
                    ux_1 = _S484;
                    uy_1 = _S485;
                }
                else
                {
                    if(!plainTextures)
                    {
                        _S479 = _S475 != u32(0);
                    }
                    else
                    {
                        _S479 = false;
                    }
                    if(_S479)
                    {
                        var uv_8 : vec2<f32> = genUv_0(k_4, _S442.posEye_0, _S442.normalEye_0, _S442.posLocal_0, _S442.normalLocal_0, front_2);
                        var _S486 : vec2<f32> = genUv_0(k_4, _S442.posEye_0 + _S450, _S442.normalEye_0 + _S463, _S442.posLocal_0 + _S465, _S442.normalLocal_0 + _S467, front_2) - uv_8;
                        var _S487 : vec2<f32> = genUv_0(k_4, _S442.posEye_0 + _S451, _S442.normalEye_0 + _S464, _S442.posLocal_0 + _S466, _S442.normalLocal_0 + _S468, front_2) - uv_8;
                        uv_6 = uv_8;
                        ux_1 = _S486;
                        uy_1 = _S487;
                    }
                    else
                    {
                        uv_6 = _S483;
                        ux_1 = ux_0;
                        uy_1 = uy_0;
                    }
                }
                var _S488 : u32 = k_4;
                var _S489 : vec4<f32> = sampleTex_0(k_4, uv_6, ux_1, uy_1);
                texels_0[_S488] = _S489;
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
        var _S490 : u32 = k_4 + u32(1);
        duvx_0 = duvx_1;
        duvy_0 = duvy_1;
        k_4 = _S490;
    }
    var _S491 : vec4<f32> = I_0.material_0.diffuse_0;
    var _S492 : vec3<f32> = I_0.material_0.emissive_0;
    var _S493 : f32 = I_0.material_0.ambientIntensity_0;
    var _S494 : vec3<f32> = I_0.material_0.specular_0;
    var _S495 : f32 = I_0.material_0.shininess_0;
    var _S496 : f32 = I_0.material_0.metallic_0;
    var _S497 : f32 = I_0.material_0.roughness_0;
    var _S498 : f32 = I_0.material_0.normalScale_0;
    var _S499 : f32 = I_0.material_0.occlusionStrength_0;
    var _S500 : bool = !front_2;
    if(_S500)
    {
        _S443 = (I_0.hasBack_0) != u32(0);
    }
    else
    {
        _S443 = false;
    }
    var m_3 : Material_0;
    if(_S443)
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
        m_3.diffuse_0 = _S491;
        m_3.emissive_0 = _S492;
        m_3.ambientIntensity_0 = _S493;
        m_3.specular_0 = _S494;
        m_3.shininess_0 = _S495;
        m_3.metallic_0 = _S496;
        m_3.roughness_0 = _S497;
        m_3.normalScale_0 = _S498;
        m_3.occlusionStrength_0 = _S499;
    }
    var _S501 : bool = (I_0.shading_0) == u32(1);
    if(!classicSurface)
    {
        _S443 = (I_0.shading_0) == u32(2);
    }
    else
    {
        _S443 = false;
    }
    var _S502 : Material_0 = m_3;
    var base_2 : vec3<f32> = select(select(m_3.diffuse_0.xyz, m_3.emissive_0, _S501), _S442.color_2.xyz, (I_0.hasColors_0) != u32(0));
    var _S503 : vec4<f32> = vec4<f32>(base_2, select(m_3.diffuse_0.w, _S442.color_2.w, (I_0.hasColors_0) == u32(2)));
    if(classicSurface)
    {
        _S440 = (T_0.stages_0) != u32(0);
    }
    else
    {
        _S440 = false;
    }
    var acc_0 : vec4<f32>;
    if(_S440)
    {
        var _S504 : vec4<f32> = at_3(u32(0), u32(0), _S442.uv01_0.xy, false);
        acc_0 = clamp(_S504 * _S503, _S471, vec4<f32>(1.0f));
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
            _S440 = (k_4 < (T_0.stages_0));
        }
        else
        {
            _S440 = false;
        }
        if(_S440)
        {
        }
        else
        {
            break;
        }
        var _S505 : u32 = k_4;
        var _S506 : u32 = T_0.t_0.data_4[_S505].source_0;
        var a2_1 : vec4<f32>;
        if((T_0.t_0.data_4[_S505].source_0) == u32(1))
        {
            a2_1 = vec4<f32>(base_2, _S503.w);
        }
        else
        {
            if(_S506 == u32(2))
            {
                a2_1 = vec4<f32>(select(m_3.specular_0, vec3<f32>(1.0f), (I_0.shading_0) != u32(0)), _S503.w);
            }
            else
            {
                if(_S506 == u32(3))
                {
                    a2_1 = T_0.t_0.data_4[_S505].factor_0;
                }
                else
                {
                    a2_1 = acc_0;
                }
            }
        }
        var _S507 : f32 = _S503.w;
        var _S508 : f32 = T_0.t_0.data_4[_S505].factor_0.w;
        var acc_1 : vec4<f32> = vec4<f32>(combine_0(T_0.t_0.data_4[_S505].modeRGB_0, texels_0[k_4], a2_1, acc_0, _S507, _S508).xyz, combine_0(T_0.t_0.data_4[_S505].modeA_0, texels_0[k_4], a2_1, acc_0, _S507, _S508).w);
        var _S509 : u32 = T_0.t_0.data_4[_S505].func_0;
        if((T_0.t_0.data_4[_S505].func_0) == u32(1))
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
        _S440 = (I_0.alphaMode_0) == u32(2);
    }
    else
    {
        _S440 = false;
    }
    if(_S440)
    {
        _S440 = (alpha_0 < (I_0.alphaCutoff_0));
    }
    else
    {
        _S440 = false;
    }
    if(_S440)
    {
        discard;
    }
    if(shadowPass)
    {
        return _S471;
    }
    if(_S501)
    {
        return vec4<f32>(clamp(applyFog_0(base_3, _S442.posEye_0, _S442.tc3aFog_0.w), vec3<f32>(0.0f), vec3<f32>(1.0f)), alpha_0);
    }
    var Ngeo_0 : vec3<f32> = normalize(_S442.normalEye_0);
    if(_S500)
    {
        d_2 = - Ngeo_0;
    }
    else
    {
        d_2 = Ngeo_0;
    }
    if((I_0.hasNormals_0) == u32(0))
    {
        d_2 = normalize(cross(_S451, _S450));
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
        if((T_0.t_0.data_4[i32(4)].channel_0) == _S472)
        {
            _S440 = (any(((_S442.frame_0) != vec4<f32>(0.0f))));
        }
        else
        {
            _S440 = false;
        }
        if(_S440)
        {
            if(((_S442.frame_0.x) <= 1.0f))
            {
                var _S515 : vec3<f32> = decodeOct_0(_S442.frame_0.xy);
                var _S516 : vec3<f32> = _S515 - vec3<f32>(dot(_S515, d_2)) * d_2;
                if(((dot(_S516, _S516)) > 0.0f))
                {
                    var _S517 : vec3<f32> = normalize(_S516);
                    N_3 = normalize(_S517 * vec3<f32>(tsN_1.x) + cross(d_2, _S517) * vec3<f32>(f32((i32(sign((dot(d_2, decodeOct_0(_S442.frame_0.zw)))))))) * vec3<f32>(tsN_1.y) + d_2 * vec3<f32>(tsN_1.z));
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
                var Tg_0 : vec3<f32> = normalize((_S450 * vec3<f32>(_S511) - _S451 * vec3<f32>(_S512)) / _S518);
                var Tg_1 : vec3<f32> = normalize(Tg_0 - vec3<f32>(dot(Tg_0, d_2)) * d_2);
                var B_0 : vec3<f32> = cross(d_2, Tg_1);
                if(((dot(B_0, (_S451 * vec3<f32>(_S510) - _S450 * vec3<f32>(_S513)) / _S518)) < 0.0f))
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
    var _S519 : vec3<f32> = normalize(- _S442.posEye_0);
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
    S_2.physical_0 = _S443;
    S_2.specCol_0 = m_3.specular_0;
    if(!_S443)
    {
        _S440 = mapped_0(u32(6));
    }
    else
    {
        _S440 = false;
    }
    if(_S440)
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
    if(_S443)
    {
        _S440 = mapped_0(u32(6));
    }
    else
    {
        _S440 = false;
    }
    var roughness_3 : f32;
    var metallic_1 : f32;
    if(_S440)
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
    var _S524 : u32 = lightIndices_0[I_0.lightStart_0];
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
            i_13 = lightIndices_0[I_0.lightStart_0 + u32(1) + j_2];
        }
        else
        {
            i_13 = _S525;
        }
        var _S526 : Light_std430_0 = lights_0[i_13];
        var att_1 : f32 = 1.0f;
        var L_2 : vec3<f32>;
        var _S527 : bool = resolveLight_0(&(_S526), _S442.posEye_0, &(L_2), &(att_1));
        if(!_S527)
        {
            j_2 = j_2 + u32(1);
            continue;
        }
        var _S528 : u32 = _S526.faceCount_0;
        if((_S526.faceCount_0) != u32(0))
        {
            att_1 = att_1 * visibility_0(_S526.firstFace_0, _S528, _S526.shadowIntensity_1, _S442.posEye_0, d_2);
        }
        lit_0 = lit_0 + lightTerm_0(S_2, L_2, _S526.color_1 * vec3<f32>(att_1), _S526.ambient_1 * vec3<f32>(att_1));
        j_2 = j_2 + u32(1);
    }
    i_13 = u32(0);
    loop
    {
        if(!classicSurface)
        {
            _S440 = !plainTextures;
        }
        else
        {
            _S440 = false;
        }
        if(_S440)
        {
            _S441 = (i_13 < (F_0.numProjectors_0));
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
        if((((I_0.projectorMask_0) & (((u32(1) << (i_13)))))) == u32(0))
        {
            i_13 = i_13 + u32(1);
            continue;
        }
        var _S529 : u32 = i_13;
        var filt_0 : vec3<f32>;
        var _S530 : bool = projected_0(i_13, _S442.posWorld_0, &(filt_0));
        if(!_S530)
        {
            i_13 = i_13 + u32(1);
            continue;
        }
        var _S531 : bool = (F_0.projectors_0.data_1[_S529].parallel_0) != u32(0);
        var _S532 : vec3<f32> = F_0.projectors_0.data_1[_S529].at_0.xyz;
        var _S533 : vec3<f32> = select(_S532 - _S442.posEye_0, - _S532, _S531);
        var _S534 : f32 = length(_S533);
        var _S535 : vec3<f32> = select(_S520, _S533 / vec3<f32>(_S534), (_S534 > 9.999999960041972e-13f));
        if(((F_0.projectors_0.data_1[_S529].shadowIntensity_0) > 0.0f))
        {
            var _S536 : f32 = projectorVisibility_0(i_13, _S442.posEye_0, _S535, _S534);
            filt_0 = filt_0 * vec3<f32>(_S536);
        }
        lit_0 = lit_0 + lightTerm_0(S_2, select(select(vec3<f32>(0.0f, 0.0f, 1.0f), _S533 * vec3<f32>((1.0f / _S534)), (_S534 > 9.99999997475242708e-07f)), _S535, _S531), F_0.projectors_0.data_1[_S529].color_0.xyz * filt_0, F_0.projectors_0.data_1[_S529].ambient_0.xyz * filt_0);
        i_13 = i_13 + u32(1);
    }
    if(environmentLighting)
    {
        var _S537 : vec3<f32> = (((mat3x3<f32>(F_0.eyeToWorld_0.data_2[i32(0)][i32(0)], F_0.eyeToWorld_0.data_2[i32(0)][i32(1)], F_0.eyeToWorld_0.data_2[i32(0)][i32(2)], F_0.eyeToWorld_0.data_2[i32(1)][i32(0)], F_0.eyeToWorld_0.data_2[i32(1)][i32(1)], F_0.eyeToWorld_0.data_2[i32(1)][i32(2)], F_0.eyeToWorld_0.data_2[i32(2)][i32(0)], F_0.eyeToWorld_0.data_2[i32(2)][i32(1)], F_0.eyeToWorld_0.data_2[i32(2)][i32(2)])) * (N_3)));
        var _S538 : vec3<f32> = (((mat3x3<f32>(F_0.eyeToWorld_0.data_2[i32(0)][i32(0)], F_0.eyeToWorld_0.data_2[i32(0)][i32(1)], F_0.eyeToWorld_0.data_2[i32(0)][i32(2)], F_0.eyeToWorld_0.data_2[i32(1)][i32(0)], F_0.eyeToWorld_0.data_2[i32(1)][i32(1)], F_0.eyeToWorld_0.data_2[i32(1)][i32(2)], F_0.eyeToWorld_0.data_2[i32(2)][i32(0)], F_0.eyeToWorld_0.data_2[i32(2)][i32(1)], F_0.eyeToWorld_0.data_2[i32(2)][i32(2)])) * (reflect(- _S519, N_3))));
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
            var lit_1 : vec3<f32> = lit_0 + environmentTerm_0(envIndices_0[I_0.envStart_0 + j_2], S_2, roughness_3, _S537, _S538);
            j_2 = j_2 + u32(1);
            lit_0 = lit_1;
        }
    }
    if(mapped_0(u32(7)))
    {
        lit_0 = lit_0 * vec3<f32>(mix(1.0f, texels_0[i32(7)].x, m_3.occlusionStrength_0));
    }
    var lit_2 : vec3<f32> = lit_0 + emissive_1;
    if(_S443)
    {
        lit_0 = linearToSrgb_0(lit_2);
    }
    else
    {
        lit_0 = lit_2;
    }
    return vec4<f32>(applyFog_0(lit_0, _S442.posEye_0, _S442.tc3aFog_0.w), alpha_0);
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
    var _S548 : bool;
    if(!smoothText)
    {
        _S548 = (I_0.glyph_0) != u32(0);
    }
    else
    {
        _S548 = false;
    }
    if(_S548)
    {
        _S548 = ((glyphCoverage_0(v_4.uv23_0.zw)) < 0.5f);
    }
    else
    {
        _S548 = false;
    }
    return _S548;
}

fn shade_0( v_5 : VOut_0,  front_3 : bool,  sprite_1 : bool) -> vec4<f32>
{
    var _S549 : vec4<f32> = surfaceColor_0(v_5, front_3, sprite_1);
    if(cutAway_0(v_5))
    {
        discard;
    }
    return _S549;
}

override premultiply : bool = false;

fn storedBytes_0( c_19 : vec4<f32>) -> vec4<f32>
{
    var _S550 : vec4<f32> = vec4<f32>(255.0f);
    return floor(clamp(c_19, vec4<f32>(0.0f), vec4<f32>(1.0f)) * _S550 + vec4<f32>(0.5f)) / _S550;
}

fn primColor_0( c_20 : vec4<f32>) -> vec4<f32>
{
    var _S551 : bool;
    if(premultiply)
    {
        _S551 = (I_0.primitiveBlend_0) != u32(0);
    }
    else
    {
        _S551 = false;
    }
    if(_S551)
    {
        var _S552 : f32 = c_20.w;
        return vec4<f32>(c_20.xyz * vec3<f32>(_S552), _S552);
    }
    if(!byteTarget)
    {
        _S551 = true;
    }
    else
    {
        _S551 = (I_0.primitiveBlend_0) != u32(0);
    }
    if(_S551)
    {
        return c_20;
    }
    return storedBytes_0(c_20);
}

fn fsStamp_0( v_6 : ptr<function, VOut_0>) -> vec4<f32>
{
    var _S553 : bool;
    if((I_0.hasNormals_0) != u32(0))
    {
        _S553 = true;
    }
    else
    {
        _S553 = (I_0.pointSprite_0) != u32(0);
    }
    if(_S553)
    {
        var _S554 : vec4<f32> = shade_0((*v_6), true, (I_0.pointSprite_0) != u32(0));
        return primColor_0(_S554);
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
fn fsStamp( _S555 : pixelInput_0, @builtin(position) clip_5 : vec4<f32>) -> pixelOutput_0
{
    var _S556 : VOut_0 = VOut_0( clip_5, _S555.frame_2, _S555.posEye_7, _S555.normalEye_5, _S555.color_6, _S555.posWorld_2, _S555.uv01_5, _S555.uv23_5, _S555.posLocal_2, _S555.normalLocal_2, _S555.tc3aFog_2, _S555.tc3b_4, _S555.tc3c_4, _S555.tc3d_4, _S555.weights_5 );
    var _S557 : bool;
    if((I_0.hasNormals_0) != u32(0))
    {
        _S557 = true;
    }
    else
    {
        _S557 = (I_0.pointSprite_0) != u32(0);
    }
    if(_S557)
    {
        var _S558 : vec4<f32> = shade_0(_S556, true, (I_0.pointSprite_0) != u32(0));
        var _S559 : pixelOutput_0 = pixelOutput_0( primColor_0(_S558) );
        return _S559;
    }
    var _S560 : pixelOutput_0 = pixelOutput_0( primColor_0(vec4<f32>(select(I_0.material_0.emissive_0, _S555.color_6.xyz, (I_0.hasColors_0) != u32(0)), select(I_0.material_0.diffuse_0.w, _S555.color_6.w, (I_0.hasColors_0) == u32(2)))) );
    return _S560;
}

fn segmentOn_0( v_7 : VOut_0) -> bool
{
    var _S561 : bool;
    var _S562 : vec2<f32> = v_7.uv01_0.xy;
    var _S563 : vec2<f32> = v_7.uv01_0.zw;
    var _S564 : u32 = u32(v_7.uv23_0.y + 0.5f);
    var _S565 : f32 = select(0.0f, stampSide_0(I_0.lineWidth_0) * 0.5f, wideLine);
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
    var _S572 : f32 = v_7.uv23_0.x;
    var _S573 : f32 = v_7.uv23_0.z;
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
fn fsSegment( _S574 : pixelInput_1, @builtin(position) clip_6 : vec4<f32>) -> pixelOutput_1
{
    var _S575 : VOut_0;
    _S575.clip_1 = clip_6;
    _S575.frame_0 = _S574.frame_3;
    _S575.posEye_0 = _S574.posEye_8;
    _S575.normalEye_0 = _S574.normalEye_6;
    _S575.color_2 = _S574.color_7;
    _S575.posWorld_0 = _S574.posWorld_3;
    _S575.uv01_0 = _S574.uv01_6;
    _S575.uv23_0 = _S574.uv23_6;
    _S575.posLocal_0 = _S574.posLocal_3;
    _S575.normalLocal_0 = _S574.normalLocal_3;
    _S575.tc3aFog_0 = _S574.tc3aFog_3;
    _S575.tc3b_0 = _S574.tc3b_5;
    _S575.tc3c_0 = _S574.tc3c_5;
    _S575.tc3d_0 = _S574.tc3d_5;
    _S575.weights_0 = _S574.weights_6;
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
    switch(I_0.hatchStyle_0)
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

fn triangleColor_0( v_8 : VOut_0,  front_4 : bool) -> vec4<f32>
{
    var _S588 : vec4<f32> = shade_0(v_8, front_4, false);
    var _S589 : bool;
    if((I_0.hatched_0) != u32(0))
    {
        _S589 = hatchAt_0(v_8.clip_1.xy, I_0.framebufferHeight_0);
    }
    else
    {
        _S589 = false;
    }
    if(_S589)
    {
        return vec4<f32>(applyFog_0(I_0.hatchColor_0, v_8.posEye_0, v_8.tc3aFog_0.w), _S588.w);
    }
    if(!fullCoverage)
    {
        _S589 = (I_0.filled_0) == u32(0);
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
fn fs( _S590 : pixelInput_2, @builtin(front_facing) front_5 : bool, @builtin(position) clip_7 : vec4<f32>) -> pixelOutput_2
{
    var _S591 : VOut_0 = VOut_0( clip_7, _S590.frame_4, _S590.posEye_9, _S590.normalEye_7, _S590.color_8, _S590.posWorld_4, _S590.uv01_7, _S590.uv23_7, _S590.posLocal_4, _S590.normalLocal_4, _S590.tc3aFog_4, _S590.tc3b_6, _S590.tc3c_6, _S590.tc3d_6, _S590.weights_7 );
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
fn fsCorner( _S594 : pixelInput_3, @builtin(position) clip_8 : vec4<f32>) -> pixelOutput_3
{
    var _S595 : VOut_0 = VOut_0( clip_8, _S594.frame_5, _S594.posEye_10, _S594.normalEye_8, _S594.color_9, _S594.posWorld_5, _S594.uv01_8, _S594.uv23_8, _S594.posLocal_5, _S594.normalLocal_5, _S594.tc3aFog_5, _S594.tc3b_7, _S594.tc3c_7, _S594.tc3d_7, _S594.weights_8 );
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
fn fsText( _S598 : pixelInput_4, @builtin(front_facing) front_6 : bool, @builtin(sample_index) k_7 : u32, @builtin(position) clip_9 : vec4<f32>) -> pixelOutput_4
{
    var _S599 : VOut_0 = VOut_0( clip_9, _S598.frame_6, _S598.posEye_11, _S598.normalEye_9, _S598.color_10, _S598.posWorld_6, _S598.uv01_9, _S598.uv23_9, _S598.posLocal_6, _S598.normalLocal_6, _S598.tc3aFog_6, _S598.tc3b_8, _S598.tc3c_8, _S598.tc3d_8, _S598.weights_9 );
    var _S600 : u32 = (k_7 & (u32(3)));
    var _S601 : vec2<f32> = _S598.uv23_9.zw;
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
fn fsShadow( _S606 : pixelInput_5, @builtin(front_facing) front_7 : bool, @builtin(position) clip_10 : vec4<f32>)
{
    var _S607 : VOut_0 = VOut_0( clip_10, _S606.frame_7, _S606.posEye_12, _S606.normalEye_10, _S606.color_11, _S606.posWorld_7, _S606.uv01_10, _S606.uv23_10, _S606.posLocal_7, _S606.normalLocal_7, _S606.tc3aFog_7, _S606.tc3b_9, _S606.tc3c_9, _S606.tc3d_9, _S606.weights_10 );
    var _S608 : bool;
    if((I_0.filled_0) == u32(0))
    {
        if((I_0.hatched_0) == u32(0))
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
    if((((I_0.indexed_0) & (u32(1)))) != u32(0))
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
        _S614 = (((I_0.coords3_0) & (u32(32)))) == u32(0);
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

fn encodeOct_0( v_9 : vec3<f32>) -> vec2<f32>
{
    var _S617 : vec2<f32> = v_9.xy / vec2<f32>(dot(abs(v_9), vec3<f32>(1.0f)));
    return select(_S617, wrapOct_0(_S617), ((v_9.z) < 0.0f));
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
    var _S621 : mat4x4<f32> = (((mat4x4<f32>(F_0.view_1.data_0[i32(0)][i32(0)], F_0.view_1.data_0[i32(0)][i32(1)], F_0.view_1.data_0[i32(0)][i32(2)], F_0.view_1.data_0[i32(0)][i32(3)], F_0.view_1.data_0[i32(1)][i32(0)], F_0.view_1.data_0[i32(1)][i32(1)], F_0.view_1.data_0[i32(1)][i32(2)], F_0.view_1.data_0[i32(1)][i32(3)], F_0.view_1.data_0[i32(2)][i32(0)], F_0.view_1.data_0[i32(2)][i32(1)], F_0.view_1.data_0[i32(2)][i32(2)], F_0.view_1.data_0[i32(2)][i32(3)], F_0.view_1.data_0[i32(3)][i32(0)], F_0.view_1.data_0[i32(3)][i32(1)], F_0.view_1.data_0[i32(3)][i32(2)], F_0.view_1.data_0[i32(3)][i32(3)])) * (itemModel_0())));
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
fn vsMapped(@builtin(vertex_index) i_17 : u32) -> VOut_0
{
    var _S628 : u32 = i_17 % u32(3);
    var _S629 : vec3<u32> = triangleIds_0(i_17 - _S628);
    var o_5 : VOut_0 = captureVertex_0(_S629[_S628]);
    o_5.frame_0 = frameOf_0(i_17 / u32(3), _S629);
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
    var _S630 : Triangle_0;
    _S630.clip_11 = clip_12;
    _S630.frame_8 = frame_9;
    _S630.ids_1 = ids_2;
    _S630.sampleIndex_0 = sampleIndex_1;
    _S630.ends_0 = ends_1;
    _S630.weights_11 = weights_12;
    _S630.screen0_0 = screen0_1;
    _S630.screen1_0 = screen1_1;
    _S630.screen2_0 = screen2_1;
    return _S630;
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
    var _S631 : Corner_0;
    _S631.a_9 = a_10;
    _S631.b_7 = b_8;
    _S631.t_5 = t_6;
    _S631.clip_13 = clip_14;
    return _S631;
}

fn captureScreen_0( c_21 : vec4<f32>) -> vec4<f32>
{
    var _S632 : f32 = c_21.w;
    var _S633 : f32 = 1.0f / select(9.999999960041972e-13f, _S632, _S632 != 0.0f);
    var _S634 : vec3<f32> = c_21.xyz * vec3<f32>(_S633);
    var _S635 : vec2<f32> = vec2<f32>(0.5f);
    return vec4<f32>(F_0.origin_0 + (_S634.xy * _S635 + _S635) * F_0.viewport_0, _S634.z, _S633);
}

fn coveragePosition_0( c_22 : vec4<f32>) -> vec4<f32>
{
    var _S636 : vec2<f32> = captureScreen_0(c_22).xy - F_0.origin_0;
    var _S637 : vec2<f32> = vec2<f32>(16.0f);
    return vec4<f32>((vec2<f32>((vec2<i32>(sign((_S636))))) * floor(abs(_S636) * _S637 + vec2<f32>(0.5f)) / _S637 / F_0.viewport_0 * vec2<f32>(2.0f) - vec2<f32>(1.0f)) * vec2<f32>(c_22.w), c_22.zw);
}

fn clipTriangle_0( ids_3 : vec3<u32>,  i_18 : u32,  t_7 : ptr<function, Triangle_0>)
{
    var _S638 : array<vec4<f32>, i32(3)> = array<vec4<f32>, i32(3)>( captureVertex_0(ids_3.x).clip_1, captureVertex_0(ids_3.y).clip_1, captureVertex_0(ids_3.z).clip_1 );
    var _S639 : Corner_0 = Corner_0( u32(0), u32(0), 0.0f, vec4<f32>(0.0f) );
    var polygon_0 : array<Corner_0, i32(4)>;
    polygon_0[i32(0)] = _S639;
    polygon_0[i32(1)] = _S639;
    polygon_0[i32(2)] = _S639;
    polygon_0[i32(3)] = _S639;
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
        var _S640 : u32 = k_12 + u32(1);
        var _S641 : u32 = _S640 % u32(3);
        var _S642 : u32 = k_12;
        var _S643 : f32 = _S638[k_12].w - _S638[k_12].z;
        var _S644 : f32 = _S638[_S641].w - _S638[_S641].z;
        var _S645 : bool = (_S643 >= 0.0f);
        var count_2 : u32;
        if(_S645)
        {
            var _S646 : u32 = ids_3[k_12];
            polygon_0[count_1] = Corner_x24init_0(_S646, _S646, 0.0f, _S638[_S642]);
            count_2 = count_1 + u32(1);
        }
        else
        {
            count_2 = count_1;
        }
        if(_S645 != (_S644 >= 0.0f))
        {
            var _S647 : f32 = _S643 / (_S643 - _S644);
            polygon_0[count_2] = Corner_x24init_0(ids_3[k_12], ids_3[_S641], _S647, _S638[_S642] + product_0(_S638[_S641] - _S638[_S642], _S647));
            count_1 = count_2 + u32(1);
        }
        else
        {
            count_1 = count_2;
        }
        k_12 = _S640;
    }
    var _S648 : u32 = i_18 / u32(3) % u32(2);
    if((count_1 < (u32(3) + _S648)))
    {
        (*t_7).clip_11 = vec4<f32>(2.0f, 2.0f, 2.0f, 1.0f);
        return;
    }
    var _S649 : u32 = u32(1) + _S648;
    var _S650 : u32 = u32(2) + _S648;
    var corners_3 : array<Corner_0, i32(3)> = array<Corner_0, i32(3)>( polygon_0[i32(0)], polygon_0[_S649], polygon_0[_S650] );
    (*t_7).clip_11 = coveragePosition_0(corners_3[i_18 % u32(3)].clip_13);
    (*t_7).ids_1 = vec3<u32>(polygon_0[i32(0)].a_9, polygon_0[_S649].a_9, polygon_0[_S650].a_9);
    (*t_7).ends_0 = vec3<u32>(polygon_0[i32(0)].b_7, polygon_0[_S649].b_7, polygon_0[_S650].b_7);
    (*t_7).weights_11 = vec3<f32>(polygon_0[i32(0)].t_5, polygon_0[_S649].t_5, polygon_0[_S650].t_5);
    (*t_7).screen0_0 = captureScreen_0(polygon_0[i32(0)].clip_13);
    (*t_7).screen1_0 = captureScreen_0(polygon_0[_S649].clip_13);
    (*t_7).screen2_0 = captureScreen_0(polygon_0[_S650].clip_13);
    return;
}

@vertex
fn vsCapture(@builtin(vertex_index) i_19 : u32, @builtin(instance_index) instance_1 : u32) -> Triangle_0
{
    var _S651 : vec4<f32> = vec4<f32>(0.0f);
    var _S652 : vec3<u32> = vec3<u32>(u32(0));
    var t_8 : Triangle_0 = Triangle_x24init_0(_S651, _S651, _S652, u32(0), _S652, vec3<f32>(0.0f), _S651, _S651, _S651);
    t_8.sampleIndex_0 = instance_1;
    var _S653 : u32 = i_19 / u32(6) * u32(3);
    var _S654 : vec3<u32> = triangleIds_0(_S653);
    if((((I_0.indexed_0) & (u32(2)))) != u32(0))
    {
        t_8.frame_8 = frameOf_0(_S653 / u32(3), _S654);
    }
    clipTriangle_0(_S654, i_19, &(t_8));
    return t_8;
}

override cornerSide : f32 = 1.0f;

@vertex
fn vsCorner(@builtin(vertex_index) i_20 : u32, @builtin(instance_index) instance_2 : u32) -> VOut_0
{
    var o_6 : VOut_0 = captureVertex_0(i_20 / u32(6));
    var _S655 : vec2<f32> = o_6.clip_1.xy + (corner_0(corners_0[i_20 % u32(6)]) - vec2<f32>(0.5f)) * vec2<f32>(2.0f) * vec2<f32>(cornerSide) / F_0.viewport_0 * vec2<f32>(o_6.clip_1.w);
    o_6.clip_1.x = _S655.x;
    o_6.clip_1.y = _S655.y;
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
        var _S656 : f32 = vertexValue_0(i_21, k_13);
        d_6[k_13] = _S656 + (vertexValue_0(j_3, k_13) - _S656) * t_9;
        k_13 = k_13 + u32(1);
    }
    return unpackVertex_0(d_6);
}

fn edge_0( a_11 : vec2<f32>,  b_9 : vec2<f32>,  p_11 : vec2<f32>) -> f32
{
    var _S657 : f32 = a_11.x;
    var _S658 : f32 = a_11.y;
    return (b_9.x - _S657) * (p_11.y - _S658) - (b_9.y - _S658) * (p_11.x - _S657);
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
    var _S659 : Fragment_0;
    _S659.color_12 = color_13;
    _S659.depth_0 = depth_1;
    return _S659;
}

fn capture_0( t_10 : Triangle_0,  front_8 : bool) -> Fragment_0
{
    var _S660 : VOut_0 = edgeVertex_0(t_10.ids_1.x, t_10.ends_0.x, t_10.weights_11.x);
    var _S661 : VOut_0 = edgeVertex_0(t_10.ids_1.y, t_10.ends_0.y, t_10.weights_11.y);
    var _S662 : VOut_0 = edgeVertex_0(t_10.ids_1.z, t_10.ends_0.z, t_10.weights_11.z);
    var _S663 : vec2<f32> = t_10.screen0_0.xy;
    var _S664 : vec2<f32> = t_10.screen1_0.xy;
    var _S665 : vec2<f32> = t_10.screen2_0.xy;
    var _S666 : f32 = edge_0(_S663, _S664, _S665);
    if(((abs(_S666)) < 9.99999971718068537e-10f))
    {
        discard;
    }
    var _S667 : vec2<f32> = floor(t_10.clip_11.xy) + vec2<f32>(0.5f);
    var _S668 : vec2<f32> = vec2<f32>(_S667.x, f32(I_0.framebufferHeight_0) - _S667.y);
    var _S669 : vec3<f32> = vec3<f32>((1.0f / _S666));
    var _S670 : vec3<f32> = edges_0(_S663, _S664, _S665, _S668) * _S669 * vec3<f32>(t_10.screen0_0.w, t_10.screen1_0.w, t_10.screen2_0.w);
    var _S671 : f32 = _S670.x;
    var _S672 : f32 = _S670.y;
    var _S673 : f32 = _S670.z;
    var _S674 : f32 = _S671 + _S672 + _S673;
    var _S675 : f32 = select(0.0f, 1.0f / _S674, ((abs(_S674)) > 9.999999960041972e-13f));
    var _S676 : vec4<f32> = vec4<f32>(0.0f);
    var _S677 : vec3<f32> = vec3<f32>(0.0f);
    var v_10 : VOut_0 = VOut_x24init_0(_S676, _S676, _S677, _S677, _S676, _S677, _S676, _S676, _S677, _S677, _S676, _S677, _S677, _S677, _S676);
    v_10.frame_0 = t_10.frame_8;
    v_10.clip_1 = vec4<f32>(_S667, t_10.clip_11.zw);
    var _S678 : vec3<f32> = vec3<f32>(_S671);
    var _S679 : vec3<f32> = vec3<f32>(_S672);
    var _S680 : vec3<f32> = vec3<f32>(_S673);
    var _S681 : vec3<f32> = vec3<f32>(_S675);
    v_10.posEye_0 = (_S660.posEye_0 * _S678 + _S661.posEye_0 * _S679 + _S662.posEye_0 * _S680) * _S681;
    v_10.normalEye_0 = (_S660.normalEye_0 * _S678 + _S661.normalEye_0 * _S679 + _S662.normalEye_0 * _S680) * _S681;
    var _S682 : vec4<f32> = vec4<f32>(_S671);
    var _S683 : vec4<f32> = vec4<f32>(_S672);
    var _S684 : vec4<f32> = vec4<f32>(_S673);
    var _S685 : vec4<f32> = vec4<f32>(_S675);
    v_10.color_2 = (_S660.color_2 * _S682 + _S661.color_2 * _S683 + _S662.color_2 * _S684) * _S685;
    v_10.posWorld_0 = (_S660.posWorld_0 * _S678 + _S661.posWorld_0 * _S679 + _S662.posWorld_0 * _S680) * _S681;
    v_10.uv01_0 = (_S660.uv01_0 * _S682 + _S661.uv01_0 * _S683 + _S662.uv01_0 * _S684) * _S685;
    v_10.uv23_0 = (_S660.uv23_0 * _S682 + _S661.uv23_0 * _S683 + _S662.uv23_0 * _S684) * _S685;
    v_10.posLocal_0 = (_S660.posLocal_0 * _S678 + _S661.posLocal_0 * _S679 + _S662.posLocal_0 * _S680) * _S681;
    v_10.normalLocal_0 = (_S660.normalLocal_0 * _S678 + _S661.normalLocal_0 * _S679 + _S662.normalLocal_0 * _S680) * _S681;
    v_10.tc3aFog_0 = (_S660.tc3aFog_0 * _S682 + _S661.tc3aFog_0 * _S683 + _S662.tc3aFog_0 * _S684) * _S685;
    v_10.tc3b_0 = (_S660.tc3b_0 * _S678 + _S661.tc3b_0 * _S679 + _S662.tc3b_0 * _S680) * _S681;
    v_10.tc3c_0 = (_S660.tc3c_0 * _S678 + _S661.tc3c_0 * _S679 + _S662.tc3c_0 * _S680) * _S681;
    v_10.tc3d_0 = (_S660.tc3d_0 * _S678 + _S661.tc3d_0 * _S679 + _S662.tc3d_0 * _S680) * _S681;
    v_10.weights_0 = (_S660.weights_0 * _S682 + _S661.weights_0 * _S683 + _S662.weights_0 * _S684) * _S685;
    var _S686 : vec3<f32> = edges_0(_S663, _S664, _S665, _S668 + select(vec2<f32>(0.0f), offsets_0[t_10.sampleIndex_0], msaa)) * _S669;
    var _S687 : f32 = t_10.screen0_0.z;
    var _S688 : f32 = _S687 + _S686.y * (t_10.screen1_0.z - _S687) + _S686.z * (t_10.screen2_0.z - _S687);
    var o_7 : Fragment_0 = Fragment_x24init_0(_S676, 0.0f);
    var _S689 : vec4<f32> = triangleColor_0(v_10, front_8);
    o_7.color_12 = primColor_0(_S689);
    o_7.depth_0 = _S688;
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
fn fsCapture( _S690 : pixelInput_6, @builtin(front_facing) front_9 : bool, @builtin(sample_index) sampleIndex_3 : u32, @builtin(position) clip_15 : vec4<f32>) -> Fragment_0
{
    var _S691 : Triangle_0 = Triangle_0( clip_15, _S690.frame_10, _S690.ids_4, _S690.sampleIndex_2, _S690.ends_2, _S690.weights_13, _S690.screen0_2, _S690.screen1_2, _S690.screen2_2 );
    var _S692 : Fragment_0 = capture_0(_S691, front_9);
    var _S693 : bool;
    if(msaa)
    {
        _S693 = sampleIndex_3 != (_S690.sampleIndex_2);
    }
    else
    {
        _S693 = false;
    }
    if(_S693)
    {
        discard;
    }
    return _S692;
}

