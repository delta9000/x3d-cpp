@binding(8) @group(0) var previous_0 : texture_multisampled_2d<f32>;

struct _MatrixStorage_float4x4std140_0
{
    @align(16) data_0 : array<vec4<f32>, i32(4)>,
};

struct Vol_std140_0
{
    @align(16) invVP_0 : _MatrixStorage_float4x4std140_0,
    @align(16) invWorld_0 : _MatrixStorage_float4x4std140_0,
    @align(16) world_0 : _MatrixStorage_float4x4std140_0,
    @align(16) region_0 : vec4<f32>,
    @align(16) dims_0 : vec4<f32>,
    @align(16) ids_0 : vec4<f32>,
    @align(16) iso_0 : vec4<f32>,
    @align(16) disabled_0 : array<vec4<u32>, i32(2)>,
    @align(16) fog_0 : vec4<f32>,
    @align(16) eye_0 : vec4<f32>,
};

@binding(0) @group(0) var<uniform> V_0 : Vol_std140_0;
@binding(2) @group(0) var depthTex_0 : texture_depth_multisampled_2d;

struct VTex_std430_0
{
    @align(16) dims_1 : vec3<u32>,
    @align(4) base_0 : u32,
    @align(16) components_0 : u32,
};

@binding(3) @group(0) var<storage, read> textures_0 : array<VTex_std430_0>;

@binding(1) @group(0) var atlas_0 : texture_2d_array<f32>;

@binding(6) @group(0) var<storage, read> surfaces_0 : array<vec2<f32>>;

struct VStyle_std430_0
{
    @align(16) v_0 : array<vec4<f32>, i32(14)>,
    @align(16) density_0 : i32,
    @align(4) first_0 : u32,
    @align(8) count_0 : u32,
};

@binding(4) @group(0) var<storage, read> styles_0 : array<VStyle_std430_0>;

@binding(5) @group(0) var<storage, read> ops_0 : array<vec4<i32>>;

struct _MatrixStorage_float3x3std430_0
{
    @align(16) data_1 : array<vec3<f32>, i32(3)>,
};

struct VLight_std430_0
{
    @align(16) a_0 : vec4<f32>,
    @align(16) color_0 : vec4<f32>,
    @align(16) ldir_0 : vec4<f32>,
    @align(16) lpos_0 : vec4<f32>,
    @align(16) wpos_0 : vec4<f32>,
    @align(16) wdir_0 : vec4<f32>,
    @align(16) atten_0 : vec4<f32>,
    @align(16) worldToFalloff_0 : _MatrixStorage_float3x3std430_0,
};

@binding(7) @group(0) var<storage, read> lights_0 : array<VLight_std430_0>;

fn fullscreen_0( i_0 : u32) -> vec4<f32>
{
    return vec4<f32>(vec2<f32>(f32((((i_0 << (u32(1)))) & (u32(2)))), f32((i_0 & (u32(2))))) * vec2<f32>(2.0f) - vec2<f32>(1.0f), 0.0f, 1.0f);
}

struct vertexOutput_0
{
    @builtin(position) output_0 : vec4<f32>,
};

@vertex
fn vs(@builtin(vertex_index) i_1 : u32) -> vertexOutput_0
{
    var _S1 : vertexOutput_0 = vertexOutput_0( fullscreen_0(i_1) );
    return _S1;
}

fn stored_0( pixel_0 : vec2<i32>,  k_0 : i32) -> vec4<f32>
{
    return (textureLoad((previous_0), (pixel_0), (k_0)));
}

fn storedDepth_0( pixel_1 : vec2<i32>,  k_1 : i32) -> f32
{
    return (textureLoad((depthTex_0), (pixel_1), (k_1)));
}

fn voxelsId_0() -> i32
{
    return i32(V_0.ids_0.x);
}

var<private> gSpacing_0 : vec3<f32>;

var<private> gRefStep_0 : f32;

var<private> gStep_0 : f32;

fn safeNormalize_0( v_1 : vec3<f32>) -> vec3<f32>
{
    var _S2 : f32 = length(v_1);
    return select(vec3<f32>(0.0f), v_1 / vec3<f32>(_S2), (_S2 > 0.0f));
}

var<private> gDir_0 : vec3<f32>;

var<private> gOrigin_0 : vec3<f32>;

var<private> gDensity_0 : i32;

fn rayBox_0( o_0 : vec3<f32>,  d_0 : vec3<f32>,  t0_0 : ptr<function, f32>,  t1_0 : ptr<function, f32>) -> bool
{
    (*t0_0) = -1.00000001504746622e+30f;
    (*t1_0) = 1.00000001504746622e+30f;
    var _S3 : vec3<f32> = - V_0.dims_0.xyz / vec3<f32>(2.0f);
    var a_1 : i32 = i32(0);
    loop
    {
        if((a_1 < i32(3)))
        {
        }
        else
        {
            break;
        }
        var _S4 : i32 = a_1;
        if(((abs(d_0[a_1])) < 9.999999960041972e-13f))
        {
            var _S5 : i32 = a_1;
            var _S6 : i32 = a_1;
            var _S7 : bool;
            if(((o_0[a_1]) < (_S3[a_1])))
            {
                _S7 = true;
            }
            else
            {
                _S7 = ((o_0[_S5]) > (- _S3[_S6]));
            }
            if(_S7)
            {
                return false;
            }
            a_1 = a_1 + i32(1);
            continue;
        }
        var ta_0 : f32 = (_S3[a_1] - o_0[a_1]) / d_0[_S4];
        var tb_0 : f32 = (- _S3[a_1] - o_0[a_1]) / d_0[_S4];
        var ta_1 : f32;
        var tb_1 : f32;
        if((ta_0 > tb_0))
        {
            ta_1 = tb_0;
            tb_1 = ta_0;
        }
        else
        {
            ta_1 = ta_0;
            tb_1 = tb_0;
        }
        (*t0_0) = max((*t0_0), ta_1);
        (*t1_0) = min((*t1_0), tb_1);
        a_1 = a_1 + i32(1);
    }
    return ((*t1_0) > (*t0_0));
}

var<private> gView_0 : vec3<f32>;

fn at_0( t_0 : f32) -> vec3<f32>
{
    return gOrigin_0 + gDir_0 * vec3<f32>(t_0);
}

fn texCoord_0( p_0 : vec3<f32>) -> vec3<f32>
{
    var _S8 : vec3<f32> = V_0.dims_0.xyz;
    return select(vec3<f32>(0.5f), p_0 / _S8 + vec3<f32>(0.5f), _S8 != vec3<f32>(0.0f));
}

fn size_0( image_0 : texture_2d_array<f32>) -> vec3<i32>
{
    var w_0 : u32;
    var h_0 : u32;
    var layers_0 : u32;
    {var dim = textureDimensions((image_0));((w_0)) = dim.x;((h_0)) = dim.y;((layers_0)) = textureNumLayers((image_0));};
    return vec3<i32>(i32(w_0), i32(h_0), i32(layers_0));
}

fn unormBytes_0( texel_0 : vec4<f32>) -> vec4<f32>
{
    var _S9 : vec4<f32> = round(texel_0 * vec4<f32>(255.0f));
    return (vec4<f32>((vec4<u32>(_S9) << (vec4<u32>(u32(8))))) + _S9 * vec4<f32>(1.0039216279983521f)) * vec4<f32>(1.52587890625e-05f);
}

fn texel_1( t_1 : ptr<function, VTex_std430_0>,  i_2 : vec3<i32>) -> vec4<f32>
{
    var _S10 : vec3<u32> = vec3<u32>(clamp(i_2, vec3<i32>(i32(0)), vec3<i32>((*t_1).dims_1) - vec3<i32>(i32(1))));
    var _S11 : u32 = (*t_1).base_0 + _S10.x + (*t_1).dims_1.x * (_S10.y + (*t_1).dims_1.y * _S10.z);
    var _S12 : vec3<u32> = vec3<u32>(size_0(atlas_0));
    var _S13 : u32 = _S12.x;
    var _S14 : u32 = _S11 / _S13;
    var _S15 : u32 = _S11 % _S13;
    var _S16 : u32 = _S12.y;
    var _S17 : u32 = _S14 % _S16;
    var _S18 : vec2<i32> = vec2<i32>(vec2<u32>(_S15, _S17));
    var _S19 : u32 = _S14 / _S16;
    var _S20 : vec4<i32> = vec4<i32>(_S18, i32(_S19), i32(0));
    return unormBytes_0((textureLoad((atlas_0), ((_S20)).xy, i32(((_S20)).z), ((_S20)).w)));
}

fn samp_0( i_3 : i32,  stp_0 : vec3<f32>,  interpolate_0 : bool) -> vec4<f32>
{
    var _S21 : VTex_std430_0 = textures_0[i_3];
    var _S22 : vec3<f32> = clamp(stp_0, vec3<f32>(-1.0f), vec3<f32>(2.0f)) * vec3<f32>(_S21.dims_1);
    if(!interpolate_0)
    {
        var _S23 : vec4<f32> = texel_1(&(_S21), vec3<i32>(floor(_S22)));
        return _S23;
    }
    var _S24 : vec3<f32> = _S22 - vec3<f32>(0.5f);
    var _S25 : vec3<f32> = floor(_S24);
    var _S26 : vec3<i32> = vec3<i32>(_S25);
    var _S27 : vec3<f32> = _S24 - _S25;
    var _S28 : vec4<f32> = vec4<f32>(0.0f);
    var k_2 : i32 = i32(0);
    var sum_0 : vec4<f32> = _S28;
    loop
    {
        if((k_2 < i32(8)))
        {
        }
        else
        {
            break;
        }
        var _S29 : vec3<i32> = vec3<i32>((k_2 & (i32(1))), (((k_2 >> (u32(1)))) & (i32(1))), (((k_2 >> (u32(2)))) & (i32(1))));
        var _S30 : vec3<f32> = select(vec3<f32>(1.0f) - _S27, _S27, _S29 == vec3<i32>(i32(1)));
        var _S31 : vec4<f32> = texel_1(&(_S21), _S26 + _S29);
        var sum_1 : vec4<f32> = sum_0 + _S31 * vec4<f32>((_S30.x * _S30.y * _S30.z));
        k_2 = k_2 + i32(1);
        sum_0 = sum_1;
    }
    return sum_0;
}

fn scalar_0( stp_1 : vec3<f32>) -> f32
{
    var _S32 : vec4<f32> = samp_0(voxelsId_0(), stp_1, true);
    return _S32.x;
}

fn march_0( t0_1 : f32,  t1_1 : f32,  spacing_0 : f32) -> vec2<f32>
{
    var _S33 : f32 = t1_1 - t0_1;
    var _S34 : bool;
    if(!(_S33 > 0.0f))
    {
        _S34 = true;
    }
    else
    {
        _S34 = !(spacing_0 > 0.0f);
    }
    if(_S34)
    {
        return vec2<f32>(1.0f, 0.0f);
    }
    var _S35 : f32 = ceil(_S33 / spacing_0);
    if(!(_S35 <= 6.5536e+04f))
    {
        return vec2<f32>(_S33 / 6.5536e+04f, 6.5536e+04f);
    }
    return vec2<f32>(spacing_0, _S35);
}

fn elements_0() -> u32
{
    var _S36 : vec2<u32> = vec2<u32>(arrayLength(&textures_0), 32);
    return _S36.x;
}

fn texOk_0( i_4 : i32) -> bool
{
    var _S37 : bool;
    if((i_4 >= i32(0)))
    {
        var _S38 : u32 = u32(i_4);
        var _S39 : u32 = elements_0();
        _S37 = (_S38 < _S39);
    }
    else
    {
        _S37 = false;
    }
    if(_S37)
    {
        _S37 = (textures_0[i_4].dims_1.x) != u32(0);
    }
    else
    {
        _S37 = false;
    }
    return _S37;
}

fn vecTexOk_0( i_5 : i32) -> bool
{
    var _S40 : bool;
    if(texOk_0(i_5))
    {
        _S40 = ((textures_0[i_5].components_0) >= u32(3));
    }
    else
    {
        _S40 = false;
    }
    return _S40;
}

fn gradient_0( stp_2 : vec3<f32>) -> vec3<f32>
{
    var _S41 : i32 = i32(V_0.ids_0.y);
    if(vecTexOk_0(_S41))
    {
        var _S42 : vec4<f32> = samp_0(_S41, stp_2, true);
        return _S42.xyz * vec3<f32>(2.0f) - vec3<f32>(1.0f);
    }
    var _S43 : vec3<f32> = vec3<f32>(1.0f) / vec3<f32>(textures_0[voxelsId_0()].dims_1);
    var _S44 : vec3<f32> = vec3<f32>(_S43.x, 0.0f, 0.0f);
    var _S45 : f32 = scalar_0(stp_2 + _S44);
    var _S46 : f32 = scalar_0(stp_2 - _S44);
    var _S47 : f32 = _S45 - _S46;
    var _S48 : vec3<f32> = vec3<f32>(0.0f, _S43.y, 0.0f);
    var _S49 : f32 = scalar_0(stp_2 + _S48);
    var _S50 : f32 = scalar_0(stp_2 - _S48);
    var _S51 : f32 = _S49 - _S50;
    var _S52 : vec3<f32> = vec3<f32>(0.0f, 0.0f, _S43.z);
    var _S53 : f32 = scalar_0(stp_2 + _S52);
    var _S54 : f32 = scalar_0(stp_2 - _S52);
    return vec3<f32>(_S47, _S51, _S53 - _S54) * vec3<f32>(0.5f);
}

fn sv_0( s_0 : i32,  k_3 : u32) -> vec4<f32>
{
    return styles_0[s_0].v_0[k_3];
}

fn opacityMap_0( s_1 : i32,  voxel_0 : vec4<f32>,  c_0 : vec4<f32>) -> vec4<f32>
{
    var _S55 : i32 = i32(sv_0(s_1, u32(0)).w);
    if(!texOk_0(_S55))
    {
        return vec4<f32>(c_0.xyz, voxel_0.x);
    }
    var _S56 : VTex_std430_0 = textures_0[voxelsId_0()];
    var _S57 : f32 = voxel_0.x;
    var comp_0 : vec3<f32> = vec3<f32>(_S57, 0.0f, 0.0f);
    if((_S56.components_0) == u32(2))
    {
        comp_0[i32(1)] = voxel_0.w;
    }
    if(((_S56.components_0) >= u32(3)))
    {
        comp_0 = vec3<f32>(_S57, voxel_0.y, voxel_0.z);
    }
    var _S58 : vec4<f32> = samp_0(_S55, vec3<f32>(comp_0.x, select(0.5f, comp_0.y, ((textures_0[_S55].dims_1.y) > u32(1))), select(0.5f, comp_0.z, ((textures_0[_S55].dims_1.z) > u32(1)))), true);
    return _S58;
}

fn power_0( x_0 : f32,  y_0 : f32) -> f32
{
    return select(pow(x_0, y_0), 1.0f, y_0 == 0.0f);
}

fn normalAt_0( s_2 : i32,  stp_3 : vec3<f32>) -> vec3<f32>
{
    var _S59 : i32 = i32(sv_0(s_2, u32(0)).z);
    if(vecTexOk_0(_S59))
    {
        var _S60 : vec4<f32> = samp_0(_S59, stp_3, true);
        return safeNormalize_0(_S60.xyz * vec3<f32>(2.0f) - vec3<f32>(1.0f));
    }
    var _S61 : vec3<f32> = gradient_0(stp_3);
    if(((length(_S61)) < 9.99999997475242708e-07f))
    {
        return vec3<f32>(0.0f);
    }
    return - safeNormalize_0(_S61 / gSpacing_0);
}

fn toHsv_0( c_1 : vec3<f32>) -> vec3<f32>
{
    var _S62 : f32 = c_1.x;
    var _S63 : f32 = c_1.y;
    var _S64 : f32 = c_1.z;
    var _S65 : f32 = max(_S62, max(_S63, _S64));
    var _S66 : f32 = _S65 - min(_S62, min(_S63, _S64));
    var h_1 : f32;
    if((_S66 > 0.0f))
    {
        if(_S65 == _S62)
        {
            var h_2 : f32 = (_S63 - _S64) / _S66;
            h_1 = h_2 - 6.0f * trunc(h_2 / 6.0f);
        }
        else
        {
            if(_S65 == _S63)
            {
                h_1 = (_S64 - _S62) / _S66 + 2.0f;
            }
            else
            {
                h_1 = (_S62 - _S63) / _S66 + 4.0f;
            }
        }
        var h_3 : f32 = h_1 / 6.0f;
        if((h_3 < 0.0f))
        {
            h_1 = h_3 + 1.0f;
        }
        else
        {
            h_1 = h_3;
        }
    }
    else
    {
        h_1 = 0.0f;
    }
    return vec3<f32>(h_1, select(0.0f, _S66 / _S65, (_S65 > 0.0f)), _S65);
}

fn fromHsv_0( h_4 : f32,  s_3 : f32,  v_2 : f32) -> vec3<f32>
{
    var _S67 : f32 = v_2 * s_3;
    var _S68 : f32 = h_4 * 6.0f;
    var _S69 : f32 = _S67 * (1.0f - abs(_S68 - 2.0f * trunc(_S68 / 2.0f) - 1.0f));
    var _S70 : vec3<f32> = vec3<f32>(_S67, 0.0f, _S69);
    var rgb_0 : vec3<f32>;
    if((_S68 < 1.0f))
    {
        rgb_0 = vec3<f32>(_S67, _S69, 0.0f);
    }
    else
    {
        if((_S68 < 2.0f))
        {
            rgb_0 = vec3<f32>(_S69, _S67, 0.0f);
        }
        else
        {
            if((_S68 < 3.0f))
            {
                rgb_0 = vec3<f32>(0.0f, _S67, _S69);
            }
            else
            {
                if((_S68 < 4.0f))
                {
                    rgb_0 = vec3<f32>(0.0f, _S69, _S67);
                }
                else
                {
                    if((_S68 < 5.0f))
                    {
                        rgb_0 = vec3<f32>(_S69, 0.0f, _S67);
                    }
                    else
                    {
                        rgb_0 = _S70;
                    }
                }
            }
        }
    }
    return rgb_0 + vec3<f32>((v_2 - _S67));
}

fn cartoonMix_0( par_0 : vec4<f32>,  orth_0 : vec4<f32>,  w_1 : f32) -> vec4<f32>
{
    var _S71 : vec3<f32> = toHsv_0(par_0.xyz);
    var a_2 : vec3<f32> = _S71;
    var b_0 : vec3<f32> = toHsv_0(orth_0.xyz);
    if((_S71.y) == 0.0f)
    {
        a_2[i32(0)] = b_0.x;
    }
    if((b_0.y) == 0.0f)
    {
        b_0[i32(0)] = a_2.x;
    }
    var dh_0 : f32 = b_0.x - a_2.x;
    var dh_1 : f32;
    if((dh_0 > 0.5f))
    {
        dh_1 = dh_0 - 1.0f;
    }
    else
    {
        dh_1 = dh_0;
    }
    if((dh_1 < -0.5f))
    {
        dh_1 = dh_1 + 1.0f;
    }
    var h_5 : f32 = a_2.x + w_1 * dh_1;
    var h_6 : f32;
    if((h_5 < 0.0f))
    {
        h_6 = h_5 + 1.0f;
    }
    else
    {
        h_6 = h_5;
    }
    if((h_6 >= 1.0f))
    {
        h_6 = h_6 - 1.0f;
    }
    var _S72 : f32 = par_0.w;
    return vec4<f32>(fromHsv_0(h_6, a_2.y + w_1 * (b_0.y - a_2.y), a_2.z + w_1 * (b_0.z - a_2.z)), _S72 + w_1 * (orth_0.w - _S72));
}

fn spotAngle_0( axis_0 : vec3<f32>,  fromLight_0 : vec3<f32>,  d_1 : f32) -> f32
{
    var _S73 : f32 = length(axis_0);
    var _S74 : f32 = clamp(dot(axis_0 / vec3<f32>(select(1.0f, _S73, (_S73 > 9.999999960041972e-13f))), fromLight_0) / d_1, -1.0f, 1.0f);
    return atan2(sqrt((1.0f - _S74) * (1.0f + _S74)), _S74);
}

fn fogged_0( c_2 : vec3<f32>,  world_1 : vec3<f32>) -> vec3<f32>
{
    var _S75 : f32 = V_0.eye_0.w;
    var _S76 : bool;
    if((V_0.fog_0.w) == 0.0f)
    {
        _S76 = true;
    }
    else
    {
        _S76 = (_S75 <= 0.0f);
    }
    if(_S76)
    {
        return c_2;
    }
    var _S77 : f32 = length(world_1 - V_0.eye_0.xyz);
    var f_0 : f32;
    if((_S77 < _S75))
    {
        var _S78 : f32 = _S75 - _S77;
        f_0 = select(_S78 / _S75, exp(- _S77 / _S78), (V_0.fog_0.w) == 2.0f);
    }
    else
    {
        f_0 = 0.0f;
    }
    return c_2 * vec3<f32>(f_0) + V_0.fog_0.xyz * vec3<f32>((1.0f - f_0));
}

fn toLight_0( _S79 : i32,  _S80 : vec3<f32>) -> vec3<f32>
{
    if((lights_0[_S79].a_0.x) == 0.0f)
    {
        return lights_0[_S79].ldir_0.xyz;
    }
    return safeNormalize_0(lights_0[_S79].lpos_0.xyz - _S80);
}

fn falloff_0( _S81 : i32,  _S82 : vec3<f32>) -> f32
{
    var _S83 : vec4<f32> = lights_0[_S81].a_0;
    var _S84 : f32 = lights_0[_S81].a_0.x;
    if(_S84 == 0.0f)
    {
        return 1.0f;
    }
    var _S85 : mat3x3<f32> = mat3x3<f32>(lights_0[_S81].worldToFalloff_0.data_1[i32(0)][i32(0)], lights_0[_S81].worldToFalloff_0.data_1[i32(0)][i32(1)], lights_0[_S81].worldToFalloff_0.data_1[i32(0)][i32(2)], lights_0[_S81].worldToFalloff_0.data_1[i32(1)][i32(0)], lights_0[_S81].worldToFalloff_0.data_1[i32(1)][i32(1)], lights_0[_S81].worldToFalloff_0.data_1[i32(1)][i32(2)], lights_0[_S81].worldToFalloff_0.data_1[i32(2)][i32(0)], lights_0[_S81].worldToFalloff_0.data_1[i32(2)][i32(1)], lights_0[_S81].worldToFalloff_0.data_1[i32(2)][i32(2)]);
    var _S86 : vec3<f32> = (((_S85) * (_S82 - lights_0[_S81].wpos_0.xyz)));
    var _S87 : f32 = length(_S86);
    if((_S87 > (_S83.w)))
    {
        return 0.0f;
    }
    var f_1 : f32 = 1.0f / max(lights_0[_S81].atten_0.x + lights_0[_S81].atten_0.y * _S87 + lights_0[_S81].atten_0.z * _S87 * _S87, 1.0f);
    var _S88 : bool;
    if(_S84 == 2.0f)
    {
        _S88 = (_S87 > 0.0f);
    }
    else
    {
        _S88 = false;
    }
    var f_2 : f32;
    if(_S88)
    {
        var _S89 : f32 = spotAngle_0((((_S85) * (lights_0[_S81].wdir_0.xyz))), _S86, _S87);
        var _S90 : f32 = lights_0[_S81].color_0.w;
        var _S91 : f32 = lights_0[_S81].ldir_0.w;
        if((_S89 >= _S91))
        {
            return 0.0f;
        }
        if((_S89 > _S90))
        {
            _S88 = (_S91 > _S90);
        }
        else
        {
            _S88 = false;
        }
        if(_S88)
        {
            f_2 = f_1 * ((_S89 - _S91) / (_S90 - _S91));
        }
        else
        {
            f_2 = f_1;
        }
    }
    else
    {
        f_2 = f_1;
    }
    return f_2;
}

fn lightDistance_0( _S92 : i32,  _S93 : vec3<f32>) -> f32
{
    if((lights_0[_S92].a_0.x) == 0.0f)
    {
        return 1.00000001504746622e+30f;
    }
    return length(lights_0[_S92].lpos_0.xyz - _S93);
}

fn shadowTransmittance_0( _S94 : i32,  _S95 : vec3<f32>) -> f32
{
    var _S96 : vec3<f32> = toLight_0(_S94, _S95);
    var t0_2 : f32 = 0.0f;
    var t1_2 : f32 = 0.0f;
    var _S97 : bool = rayBox_0(_S95, _S96, &(t0_2), &(t1_2));
    if(!_S97)
    {
        return 1.0f;
    }
    var _S98 : f32 = min(t1_2, lightDistance_0(_S94, _S95));
    t1_2 = _S98;
    var _S99 : vec2<f32> = march_0(0.0f, _S98, gStep_0 * 2.0f);
    var i_6 : i32 = i32(1);
    var trans_0 : f32 = 1.0f;
    loop
    {
        var _S100 : bool;
        if((i_6 < i32(_S99.y)))
        {
            _S100 = (trans_0 > 0.004999999888241291f);
        }
        else
        {
            _S100 = false;
        }
        if(_S100)
        {
        }
        else
        {
            break;
        }
        var _S101 : f32 = _S99.x;
        var _S102 : vec4<f32> = samp_0(voxelsId_0(), texCoord_0(_S95 + _S96 * vec3<f32>((f32(i_6) * _S101))), true);
        var c_3 : vec4<f32> = _S102;
        if((gDensity_0 >= i32(0)))
        {
            var _S103 : vec4<f32> = opacityMap_0(gDensity_0, _S102, c_3);
            c_3 = _S103;
        }
        else
        {
            if((V_0.dims_0.w) == 2.0f)
            {
                c_3[i32(3)] = _S102.x;
            }
        }
        var trans_1 : f32 = trans_0 * pow(1.0f - clamp(c_3.w, 0.0f, 1.0f), _S101 / gRefStep_0);
        i_6 = i_6 + i32(1);
        trans_0 = trans_1;
    }
    return trans_0;
}

fn applyLeaf_0( s_4 : i32,  p_1 : vec3<f32>,  stp_4 : vec3<f32>,  voxel_1 : vec4<f32>,  cin_0 : vec4<f32>) -> vec4<f32>
{
    var c_4 : vec4<f32> = cin_0;
    if((sv_0(s_4, u32(0)).y) == 0.0f)
    {
        return c_4;
    }
    var _S104 : u32 = u32(sv_0(s_4, u32(0)).x);
    if(_S104 == u32(1))
    {
        var _S105 : vec4<f32> = opacityMap_0(s_4, voxel_1, c_4);
        return _S105;
    }
    if(_S104 == u32(2))
    {
        var _S106 : vec3<f32> = vec3<f32>(1.0f) / vec3<f32>(textures_0[voxelsId_0()].dims_1);
        var _S107 : f32 = scalar_0(stp_4);
        var _S108 : f32 = scalar_0(stp_4 + vec3<f32>(_S106.x, 0.0f, 0.0f));
        var _S109 : f32 = _S108 - _S107;
        var _S110 : f32 = scalar_0(stp_4 + vec3<f32>(0.0f, _S106.y, 0.0f));
        var _S111 : f32 = _S110 - _S107;
        var _S112 : f32 = scalar_0(stp_4 + vec3<f32>(0.0f, 0.0f, _S106.z));
        var _S113 : vec4<f32> = sv_0(s_4, u32(1));
        c_4[i32(3)] = c_4.w * (_S113.x + _S113.y * power_0(length(vec3<f32>(_S109, _S111, _S112 - _S107)), _S113.z));
        return c_4;
    }
    var _S114 : bool;
    if(_S104 == u32(6))
    {
        _S114 = true;
    }
    else
    {
        _S114 = _S104 == u32(4);
    }
    if(_S114)
    {
        _S114 = true;
    }
    else
    {
        _S114 = _S104 == u32(10);
    }
    if(_S114)
    {
        return c_4;
    }
    var _S115 : f32 = sv_0(s_4, u32(6)).z;
    var _S116 : bool = ((sv_0(s_4, u32(7)).x) > 0.0f);
    var _S117 : bool = _S104 == u32(8);
    if(_S117)
    {
        _S114 = _S115 == 0.0f;
    }
    else
    {
        _S114 = false;
    }
    if(_S114)
    {
        if(_S116)
        {
            c_4 = vec4<f32>(sv_0(s_4, u32(8)).xyz, c_4.w * (1.0f - sv_0(s_4, u32(7)).w));
        }
        return c_4;
    }
    var _S118 : vec3<f32> = normalAt_0(s_4, stp_4);
    if((length(_S118)) == 0.0f)
    {
        return c_4;
    }
    var _S119 : f32 = dot(_S118, gView_0);
    var w_2 : f32;
    if(_S104 == u32(3))
    {
        if((_S119 < 0.0f))
        {
            c_4[i32(3)] = 0.0f;
            return c_4;
        }
        var _S120 : f32 = acos(min(1.0f, _S119));
        var _S121 : i32 = max(i32(1), i32(sv_0(s_4, u32(1)).w));
        var _S122 : vec4<f32> = sv_0(s_4, u32(2));
        var col_0 : vec4<f32>;
        if(_S121 != i32(1))
        {
            var _S123 : i32 = _S121 - i32(1);
            var _S124 : f32 = f32(_S121);
            var _S125 : i32 = min(_S123, i32(_S120 / 1.5707962512969971f * _S124));
            var _S126 : f32 = 1.0f - (f32(_S125) + 0.5f) / _S124;
            if(_S125 == i32(0))
            {
                w_2 = 1.0f;
            }
            else
            {
                if(_S125 == _S123)
                {
                    w_2 = 0.0f;
                }
                else
                {
                    w_2 = _S126;
                }
            }
            col_0 = cartoonMix_0(sv_0(s_4, u32(3)), sv_0(s_4, u32(2)), w_2);
        }
        else
        {
            col_0 = _S122;
        }
        return vec4<f32>(col_0.xyz, c_4.w * col_0.w);
    }
    if(_S104 == u32(5))
    {
        var _S127 : f32 = abs(_S119);
        if((_S127 >= (cos(sv_0(s_4, u32(5)).x))))
        {
            return c_4;
        }
        return vec4<f32>(c_4.xyz * vec3<f32>(_S127) + sv_0(s_4, u32(4)).xyz * vec3<f32>((1.0f - _S127)), c_4.w);
    }
    if(_S104 == u32(7))
    {
        c_4[i32(3)] = c_4.w * (sv_0(s_4, u32(6)).x + sv_0(s_4, u32(5)).w * power_0(1.0f - abs(_S119), sv_0(s_4, u32(6)).y));
        return c_4;
    }
    var k_4 : i32;
    var rgb_1 : vec3<f32>;
    if(_S104 == u32(9))
    {
        var _S128 : vec3<f32> = vec3<f32>(0.0f);
        k_4 = i32(0);
        rgb_1 = _S128;
        loop
        {
            if((k_4 < i32(V_0.ids_0.w)))
            {
            }
            else
            {
                break;
            }
            var _S129 : f32 = (1.0f + dot(toLight_0(k_4, p_1), _S118)) / 2.0f;
            var rgb_2 : vec3<f32> = rgb_1 + (vec3<f32>(_S129) * sv_0(s_4, u32(12)).xyz + vec3<f32>((1.0f - _S129)) * sv_0(s_4, u32(11)).xyz);
            k_4 = k_4 + i32(1);
            rgb_1 = rgb_2;
        }
        return vec4<f32>(clamp(rgb_1, _S128, vec3<f32>(1.0f)), c_4.w);
    }
    if(_S117)
    {
        var _S130 : f32 = select(1.0f, 1.0f - sv_0(s_4, u32(7)).w, _S116);
        var _S131 : vec3<f32> = select(c_4.xyz, sv_0(s_4, u32(8)).xyz, _S116);
        var _S132 : vec3<f32> = vec3<f32>(0.0f);
        var _S133 : vec3<f32> = select(_S132, sv_0(s_4, u32(9)).xyz, _S116);
        var _S134 : vec3<f32> = select(_S132, sv_0(s_4, u32(10)).xyz, _S116);
        var _S135 : f32 = select(0.0f, sv_0(s_4, u32(7)).y, _S116);
        var _S136 : f32 = select(0.0f, sv_0(s_4, u32(7)).z * 128.0f, _S116);
        var _S137 : vec3<f32> = (((mat4x4<f32>(V_0.world_0.data_0[i32(0)][i32(0)], V_0.world_0.data_0[i32(0)][i32(1)], V_0.world_0.data_0[i32(0)][i32(2)], V_0.world_0.data_0[i32(0)][i32(3)], V_0.world_0.data_0[i32(1)][i32(0)], V_0.world_0.data_0[i32(1)][i32(1)], V_0.world_0.data_0[i32(1)][i32(2)], V_0.world_0.data_0[i32(1)][i32(3)], V_0.world_0.data_0[i32(2)][i32(0)], V_0.world_0.data_0[i32(2)][i32(1)], V_0.world_0.data_0[i32(2)][i32(2)], V_0.world_0.data_0[i32(2)][i32(3)], V_0.world_0.data_0[i32(3)][i32(0)], V_0.world_0.data_0[i32(3)][i32(1)], V_0.world_0.data_0[i32(3)][i32(2)], V_0.world_0.data_0[i32(3)][i32(3)])) * (vec4<f32>(p_1, 1.0f)))).xyz;
        k_4 = i32(0);
        rgb_1 = _S134;
        loop
        {
            if((k_4 < i32(V_0.ids_0.w)))
            {
            }
            else
            {
                break;
            }
            var _S138 : i32 = k_4;
            var _S139 : f32 = falloff_0(k_4, _S137);
            if((_S139 <= 0.0f))
            {
                k_4 = k_4 + i32(1);
                continue;
            }
            var _S140 : vec3<f32> = toLight_0(k_4, p_1);
            var _S141 : f32 = max(0.0f, dot(_S118, _S140));
            var _S142 : f32 = select(0.0f, power_0(max(0.0f, dot(_S118, safeNormalize_0(_S140 + gView_0))), _S136), ((_S133.x + _S133.y + _S133.z) > 0.0f));
            if(((sv_0(s_4, u32(6)).w) > 0.0f))
            {
                var _S143 : f32 = shadowTransmittance_0(k_4, p_1);
                w_2 = _S143;
            }
            else
            {
                w_2 = 1.0f;
            }
            var _S144 : vec3<f32> = lights_0[_S138].color_0.xyz;
            rgb_1 = rgb_1 + (vec3<f32>(lights_0[_S138].a_0.z) * _S144 * _S131 * vec3<f32>(_S135) + vec3<f32>(lights_0[_S138].a_0.y) * _S144 * (_S131 * vec3<f32>(_S141) + _S133 * vec3<f32>(_S142)) * vec3<f32>(w_2)) * vec3<f32>(_S139);
            k_4 = k_4 + i32(1);
        }
        return vec4<f32>(clamp(fogged_0(rgb_1, _S137), _S132, vec3<f32>(1.0f)), c_4.w * _S130);
    }
    return c_4;
}

fn weight_0( f_3 : f32,  constant_0 : f32,  table_0 : i32,  o1_0 : f32,  o2_0 : f32) -> f32
{
    if(f_3 == 1.0f)
    {
        return constant_0;
    }
    if(f_3 == 2.0f)
    {
        return o1_0;
    }
    if(f_3 == 3.0f)
    {
        return o2_0;
    }
    if(f_3 == 4.0f)
    {
        return 1.0f - o1_0;
    }
    if(f_3 == 5.0f)
    {
        return 1.0f - o2_0;
    }
    if(f_3 == 6.0f)
    {
        if(texOk_0(table_0))
        {
            var _S145 : vec4<f32> = samp_0(table_0, vec3<f32>(o1_0, o2_0, 0.5f), true);
            return _S145.x;
        }
        return o1_0;
    }
    return constant_0;
}

fn blended_0( s_5 : i32,  c_5 : vec4<f32>,  b_1 : vec4<f32>) -> vec4<f32>
{
    var _S146 : vec4<f32> = sv_0(s_5, u32(13));
    var _S147 : f32 = c_5.w;
    var _S148 : f32 = b_1.w;
    var _S149 : f32 = weight_0(_S146.x, sv_0(s_5, u32(9)).w, i32(_S146.z), _S147, _S148);
    var _S150 : f32 = weight_0(_S146.y, sv_0(s_5, u32(10)).w, i32(_S146.w), _S147, _S148);
    return clamp(c_5 * vec4<f32>(_S149) + b_1 * vec4<f32>(_S150), vec4<f32>(0.0f), vec4<f32>(1.0f));
}

fn runStyle_0( s_6 : i32,  p_2 : vec3<f32>,  stp_5 : vec3<f32>,  voxel_2 : vec4<f32>) -> vec4<f32>
{
    var _S151 : u32 = styles_0[s_6].first_0 + styles_0[s_6].count_0;
    var c_6 : vec4<f32> = voxel_2;
    var _S152 : vec4<f32> = vec4<f32>(0.0f);
    var savedC_0 : array<vec4<f32>, i32(17)>;
    savedC_0[i32(0)] = _S152;
    savedC_0[i32(1)] = _S152;
    savedC_0[i32(2)] = _S152;
    savedC_0[i32(3)] = _S152;
    savedC_0[i32(4)] = _S152;
    savedC_0[i32(5)] = _S152;
    savedC_0[i32(6)] = _S152;
    savedC_0[i32(7)] = _S152;
    savedC_0[i32(8)] = _S152;
    savedC_0[i32(9)] = _S152;
    savedC_0[i32(10)] = _S152;
    savedC_0[i32(11)] = _S152;
    savedC_0[i32(12)] = _S152;
    savedC_0[i32(13)] = _S152;
    savedC_0[i32(14)] = _S152;
    savedC_0[i32(15)] = _S152;
    savedC_0[i32(16)] = _S152;
    var savedV_0 : array<vec4<f32>, i32(17)>;
    savedV_0[i32(0)] = _S152;
    savedV_0[i32(1)] = _S152;
    savedV_0[i32(2)] = _S152;
    savedV_0[i32(3)] = _S152;
    savedV_0[i32(4)] = _S152;
    savedV_0[i32(5)] = _S152;
    savedV_0[i32(6)] = _S152;
    savedV_0[i32(7)] = _S152;
    savedV_0[i32(8)] = _S152;
    savedV_0[i32(9)] = _S152;
    savedV_0[i32(10)] = _S152;
    savedV_0[i32(11)] = _S152;
    savedV_0[i32(12)] = _S152;
    savedV_0[i32(13)] = _S152;
    savedV_0[i32(14)] = _S152;
    savedV_0[i32(15)] = _S152;
    savedV_0[i32(16)] = _S152;
    var vox_0 : vec4<f32> = voxel_2;
    var k_5 : u32 = styles_0[s_6].first_0;
    var depth_0 : i32 = i32(0);
    loop
    {
        if((k_5 < _S151))
        {
        }
        else
        {
            break;
        }
        var _S153 : vec4<i32> = ops_0[k_5];
        var _S154 : i32 = _S153.x;
        if(_S154 == i32(0))
        {
            var _S155 : vec4<f32> = applyLeaf_0(_S153.y, p_2, stp_5, vox_0, c_6);
            c_6 = _S155;
        }
        else
        {
            var vox_1 : vec4<f32>;
            var depth_1 : i32;
            if(_S154 == i32(1))
            {
                savedC_0[depth_0] = c_6;
                savedV_0[depth_0] = vox_0;
                var _S156 : i32 = depth_0 + i32(1);
                var vox_2 : vec4<f32> = samp_0(_S153.z, stp_5, true);
                c_6 = vox_2;
                var _S157 : i32 = _S153.w;
                if(_S157 == i32(0))
                {
                    c_6[i32(3)] = vox_2.x;
                }
                else
                {
                    if(_S157 == i32(2))
                    {
                        c_6 = _S152;
                    }
                }
                vox_1 = vox_2;
                depth_1 = _S156;
            }
            else
            {
                var depth_2 : i32 = depth_0 - i32(1);
                var _S158 : vec4<f32> = blended_0(_S153.y, savedC_0[depth_2], c_6);
                c_6 = _S158;
                vox_1 = savedV_0[depth_2];
                depth_1 = depth_2;
            }
            vox_0 = vox_1;
            depth_0 = depth_1;
        }
        k_5 = k_5 + u32(1);
    }
    return c_6;
}

fn over_0( acc_0 : vec4<f32>,  c_7 : vec4<f32>,  alpha_0 : f32) -> vec4<f32>
{
    var _S159 : f32 = acc_0.w;
    var _S160 : f32 = (1.0f - _S159) * clamp(alpha_0, 0.0f, 1.0f);
    return vec4<f32>(acc_0.xyz + vec3<f32>(_S160) * c_7.xyz, _S159 + _S160);
}

fn finish_0( acc_1 : vec4<f32>) -> vec4<f32>
{
    var _S161 : f32 = acc_1.w;
    if((_S161 <= 0.0f))
    {
        return vec4<f32>(0.0f);
    }
    return clamp(vec4<f32>(acc_1.xyz / vec3<f32>(_S161), _S161), vec4<f32>(0.0f), vec4<f32>(1.0f));
}

fn isoSurfaces_0( t0_3 : f32,  t1_3 : f32) -> vec4<f32>
{
    var acc_2 : vec4<f32>;
    var _S162 : i32 = i32(V_0.iso_0.y);
    if(_S162 == i32(0))
    {
        return vec4<f32>(0.0f);
    }
    var _S163 : vec4<f32> = vec4<f32>(0.0f);
    var _S164 : f32 = scalar_0(texCoord_0(at_0(t0_3)));
    var _S165 : vec2<f32> = march_0(t0_3, t1_3, gStep_0);
    var acc_3 : vec4<f32> = _S163;
    var prev_0 : f32 = _S164;
    var prevT_0 : f32 = t0_3;
    var i_7 : i32 = i32(1);
    loop
    {
        var _S166 : bool;
        if((i_7 <= (max(i32(1), i32(_S165.y)))))
        {
            _S166 = ((acc_3.w) < 0.99500000476837158f);
        }
        else
        {
            _S166 = false;
        }
        if(_S166)
        {
        }
        else
        {
            acc_2 = acc_3;
            break;
        }
        var _S167 : f32 = min(t0_3 + f32(i_7) * _S165.x, t1_3);
        var _S168 : f32 = scalar_0(texCoord_0(at_0(_S167)));
        acc_2 = acc_3;
        var k_6 : i32 = i32(0);
        loop
        {
            if((k_6 < _S162))
            {
            }
            else
            {
                break;
            }
            var _S169 : vec2<f32> = surfaces_0[select(_S162 - i32(1) - k_6, k_6, (_S168 >= prev_0))];
            var _S170 : f32 = _S169.x;
            var _S171 : bool;
            if((prev_0 < _S170))
            {
                _S171 = (_S168 >= _S170);
            }
            else
            {
                _S171 = false;
            }
            var _S172 : bool;
            if(_S171)
            {
                _S172 = true;
            }
            else
            {
                if((prev_0 > _S170))
                {
                    _S172 = (_S168 <= _S170);
                }
                else
                {
                    _S172 = false;
                }
            }
            if(!_S172)
            {
                k_6 = k_6 + i32(1);
                continue;
            }
            var _S173 : vec3<f32> = at_0(prevT_0 + (_S170 - prev_0) / (_S168 - prev_0) * (_S167 - prevT_0));
            var _S174 : vec3<f32> = texCoord_0(_S173);
            var _S175 : vec3<f32> = gradient_0(_S174);
            if(!((length(_S175)) > (V_0.iso_0.x)))
            {
                k_6 = k_6 + i32(1);
                continue;
            }
            var _S176 : vec4<f32> = samp_0(voxelsId_0(), _S174, true);
            var voxel_3 : vec4<f32> = _S176;
            voxel_3[i32(3)] = 1.0f;
            var _S177 : vec4<f32> = voxel_3;
            var _S178 : i32 = i32(_S169.y);
            var _S179 : bool = (_S178 >= i32(0));
            var _S180 : bool;
            if(_S179)
            {
                _S180 = (sv_0(_S178, u32(0)).y) == 0.0f;
            }
            else
            {
                _S180 = false;
            }
            if(_S180)
            {
                k_6 = k_6 + i32(1);
                continue;
            }
            var c_8 : vec4<f32>;
            if(_S179)
            {
                gDensity_0 = styles_0[_S178].density_0;
                var _S181 : vec4<f32> = runStyle_0(_S178, _S173, _S174, voxel_3);
                c_8 = _S181;
            }
            else
            {
                c_8 = _S177;
            }
            acc_2 = over_0(acc_2, c_8, c_8.w);
            k_6 = k_6 + i32(1);
        }
        if((_S167 >= t1_3))
        {
            break;
        }
        var _S182 : i32 = i_7 + i32(1);
        acc_3 = acc_2;
        prev_0 = _S168;
        prevT_0 = _S167;
        i_7 = _S182;
    }
    return finish_0(acc_2);
}

struct Proj_0
{
     best_0 : f32,
     alpha_1 : f32,
     sum_2 : f32,
     alphaSum_0 : f32,
     count_1 : f32,
     found_0 : bool,
     settled_0 : bool,
};

fn Proj_x24init_0( best_1 : f32,  alpha_2 : f32,  sum_3 : f32,  alphaSum_1 : f32,  count_2 : f32,  found_1 : bool,  settled_1 : bool) -> Proj_0
{
    var _S183 : Proj_0;
    _S183.best_0 = best_1;
    _S183.alpha_1 = alpha_2;
    _S183.sum_2 = sum_3;
    _S183.alphaSum_0 = alphaSum_1;
    _S183.count_1 = count_2;
    _S183.found_0 = found_1;
    _S183.settled_0 = settled_1;
    return _S183;
}

fn projectSample_0( s_7 : i32,  pr_0 : ptr<function, Proj_0>,  voxel_4 : vec4<f32>)
{
    var _S184 : f32 = (voxel_4.x + voxel_4.y + voxel_4.z) / 3.0f;
    var _S185 : VTex_std430_0 = textures_0[voxelsId_0()];
    var _S186 : bool;
    if((_S185.components_0) == u32(2))
    {
        _S186 = true;
    }
    else
    {
        _S186 = (_S185.components_0) == u32(4);
    }
    var _S187 : f32 = select(1.0f, voxel_4.w, _S186);
    (*pr_0).count_1 = (*pr_0).count_1 + 1.0f;
    (*pr_0).sum_2 = (*pr_0).sum_2 + _S184;
    (*pr_0).alphaSum_0 = (*pr_0).alphaSum_0 + _S187;
    if((*pr_0).settled_0)
    {
        return;
    }
    var _S188 : f32 = sv_0(s_7, u32(5)).y;
    if(_S188 == 3.0f)
    {
        return;
    }
    var _S189 : bool = _S188 == 1.0f;
    var _S190 : f32 = sv_0(s_7, u32(5)).z;
    if(!(*pr_0).found_0)
    {
        _S186 = true;
    }
    else
    {
        _S186 = select((_S184 < ((*pr_0).best_0)), (_S184 > ((*pr_0).best_0)), _S189);
    }
    if((_S190 > 0.0f))
    {
        var _S191 : bool = select((((*pr_0).best_0) < _S190), (((*pr_0).best_0) > _S190), _S189);
        var _S192 : bool = select((_S184 > ((*pr_0).best_0 + 9.9999997473787516e-05f)), (_S184 < ((*pr_0).best_0 - 9.9999997473787516e-05f)), _S189);
        var _S193 : bool;
        if((*pr_0).found_0)
        {
            _S193 = _S191;
        }
        else
        {
            _S193 = false;
        }
        if(_S193)
        {
            _S193 = _S192;
        }
        else
        {
            _S193 = false;
        }
        if(_S193)
        {
            (*pr_0).settled_0 = true;
            return;
        }
    }
    if(_S186)
    {
        (*pr_0).best_0 = _S184;
        (*pr_0).alpha_1 = _S187;
        (*pr_0).found_0 = true;
    }
    return;
}

fn projectResult_0( s_8 : i32,  pr_1 : Proj_0) -> vec4<f32>
{
    if((pr_1.count_1) == 0.0f)
    {
        return vec4<f32>(0.0f);
    }
    if((sv_0(s_8, u32(5)).y) == 3.0f)
    {
        var _S194 : f32 = pr_1.sum_2 / pr_1.count_1;
        return vec4<f32>(_S194, _S194, _S194, pr_1.alphaSum_0 / pr_1.count_1);
    }
    return vec4<f32>(pr_1.best_0, pr_1.best_0, pr_1.best_0, pr_1.alpha_1);
}

fn project_0( s_9 : i32,  t0_4 : f32,  t1_4 : f32) -> vec4<f32>
{
    var pr_2 : Proj_0 = Proj_x24init_0(0.0f, 0.0f, 0.0f, 0.0f, 0.0f, false, false);
    pr_2.alpha_1 = 1.0f;
    var _S195 : vec2<f32> = march_0(t0_4, t1_4, gStep_0);
    var i_8 : i32 = i32(0);
    loop
    {
        var _S196 : bool;
        if((i_8 < i32(_S195.y)))
        {
            _S196 = ((t0_4 + (f32(i_8) + 0.5f) * _S195.x) < t1_4);
        }
        else
        {
            _S196 = false;
        }
        if(_S196)
        {
        }
        else
        {
            break;
        }
        var _S197 : vec4<f32> = samp_0(voxelsId_0(), texCoord_0(at_0(t0_4 + (f32(i_8) + 0.5f) * _S195.x)), true);
        projectSample_0(s_9, &(pr_2), _S197);
        i_8 = i_8 + i32(1);
    }
    return clamp(projectResult_0(s_9, pr_2), vec4<f32>(0.0f), vec4<f32>(1.0f));
}

fn segmentAt_0( stp_6 : vec3<f32>) -> i32
{
    var _S198 : i32 = i32(V_0.ids_0.z);
    if(!texOk_0(_S198))
    {
        return i32(0);
    }
    if((any(((textures_0[_S198].dims_1) != (textures_0[voxelsId_0()].dims_1)))))
    {
        return i32(0);
    }
    var _S199 : vec4<f32> = samp_0(_S198, stp_6, false);
    return i32(round(_S199.x * 255.0f));
}

fn segmentOn_0( id_0 : i32) -> bool
{
    return (((V_0.disabled_0[id_0 / i32(128)][id_0 / i32(32) % i32(4)]) & (((u32(1) << ((u32(id_0) % u32(32)))))))) == u32(0);
}

fn applyStyle_0( s_10 : i32,  p_3 : vec3<f32>,  stp_7 : vec3<f32>,  voxel_5 : vec4<f32>) -> vec4<f32>
{
    if((s_10 < i32(0)))
    {
        return vec4<f32>(voxel_5.xyz, voxel_5.x);
    }
    if((sv_0(s_10, u32(0)).y) == 0.0f)
    {
        return vec4<f32>(0.0f);
    }
    var _S200 : vec4<f32> = runStyle_0(s_10, p_3, stp_7, voxel_5);
    return _S200;
}

fn composite_0( t0_5 : f32,  t1_5 : f32) -> vec4<f32>
{
    var style_0 : i32;
    var _S201 : vec4<f32> = vec4<f32>(0.0f);
    var _S202 : Proj_0 = Proj_0( 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, false, false );
    var projected_0 : array<Proj_0, i32(256)>;
    projected_0[i32(0)] = _S202;
    projected_0[i32(1)] = _S202;
    projected_0[i32(2)] = _S202;
    projected_0[i32(3)] = _S202;
    projected_0[i32(4)] = _S202;
    projected_0[i32(5)] = _S202;
    projected_0[i32(6)] = _S202;
    projected_0[i32(7)] = _S202;
    projected_0[i32(8)] = _S202;
    projected_0[i32(9)] = _S202;
    projected_0[i32(10)] = _S202;
    projected_0[i32(11)] = _S202;
    projected_0[i32(12)] = _S202;
    projected_0[i32(13)] = _S202;
    projected_0[i32(14)] = _S202;
    projected_0[i32(15)] = _S202;
    projected_0[i32(16)] = _S202;
    projected_0[i32(17)] = _S202;
    projected_0[i32(18)] = _S202;
    projected_0[i32(19)] = _S202;
    projected_0[i32(20)] = _S202;
    projected_0[i32(21)] = _S202;
    projected_0[i32(22)] = _S202;
    projected_0[i32(23)] = _S202;
    projected_0[i32(24)] = _S202;
    projected_0[i32(25)] = _S202;
    projected_0[i32(26)] = _S202;
    projected_0[i32(27)] = _S202;
    projected_0[i32(28)] = _S202;
    projected_0[i32(29)] = _S202;
    projected_0[i32(30)] = _S202;
    projected_0[i32(31)] = _S202;
    projected_0[i32(32)] = _S202;
    projected_0[i32(33)] = _S202;
    projected_0[i32(34)] = _S202;
    projected_0[i32(35)] = _S202;
    projected_0[i32(36)] = _S202;
    projected_0[i32(37)] = _S202;
    projected_0[i32(38)] = _S202;
    projected_0[i32(39)] = _S202;
    projected_0[i32(40)] = _S202;
    projected_0[i32(41)] = _S202;
    projected_0[i32(42)] = _S202;
    projected_0[i32(43)] = _S202;
    projected_0[i32(44)] = _S202;
    projected_0[i32(45)] = _S202;
    projected_0[i32(46)] = _S202;
    projected_0[i32(47)] = _S202;
    projected_0[i32(48)] = _S202;
    projected_0[i32(49)] = _S202;
    projected_0[i32(50)] = _S202;
    projected_0[i32(51)] = _S202;
    projected_0[i32(52)] = _S202;
    projected_0[i32(53)] = _S202;
    projected_0[i32(54)] = _S202;
    projected_0[i32(55)] = _S202;
    projected_0[i32(56)] = _S202;
    projected_0[i32(57)] = _S202;
    projected_0[i32(58)] = _S202;
    projected_0[i32(59)] = _S202;
    projected_0[i32(60)] = _S202;
    projected_0[i32(61)] = _S202;
    projected_0[i32(62)] = _S202;
    projected_0[i32(63)] = _S202;
    projected_0[i32(64)] = _S202;
    projected_0[i32(65)] = _S202;
    projected_0[i32(66)] = _S202;
    projected_0[i32(67)] = _S202;
    projected_0[i32(68)] = _S202;
    projected_0[i32(69)] = _S202;
    projected_0[i32(70)] = _S202;
    projected_0[i32(71)] = _S202;
    projected_0[i32(72)] = _S202;
    projected_0[i32(73)] = _S202;
    projected_0[i32(74)] = _S202;
    projected_0[i32(75)] = _S202;
    projected_0[i32(76)] = _S202;
    projected_0[i32(77)] = _S202;
    projected_0[i32(78)] = _S202;
    projected_0[i32(79)] = _S202;
    projected_0[i32(80)] = _S202;
    projected_0[i32(81)] = _S202;
    projected_0[i32(82)] = _S202;
    projected_0[i32(83)] = _S202;
    projected_0[i32(84)] = _S202;
    projected_0[i32(85)] = _S202;
    projected_0[i32(86)] = _S202;
    projected_0[i32(87)] = _S202;
    projected_0[i32(88)] = _S202;
    projected_0[i32(89)] = _S202;
    projected_0[i32(90)] = _S202;
    projected_0[i32(91)] = _S202;
    projected_0[i32(92)] = _S202;
    projected_0[i32(93)] = _S202;
    projected_0[i32(94)] = _S202;
    projected_0[i32(95)] = _S202;
    projected_0[i32(96)] = _S202;
    projected_0[i32(97)] = _S202;
    projected_0[i32(98)] = _S202;
    projected_0[i32(99)] = _S202;
    projected_0[i32(100)] = _S202;
    projected_0[i32(101)] = _S202;
    projected_0[i32(102)] = _S202;
    projected_0[i32(103)] = _S202;
    projected_0[i32(104)] = _S202;
    projected_0[i32(105)] = _S202;
    projected_0[i32(106)] = _S202;
    projected_0[i32(107)] = _S202;
    projected_0[i32(108)] = _S202;
    projected_0[i32(109)] = _S202;
    projected_0[i32(110)] = _S202;
    projected_0[i32(111)] = _S202;
    projected_0[i32(112)] = _S202;
    projected_0[i32(113)] = _S202;
    projected_0[i32(114)] = _S202;
    projected_0[i32(115)] = _S202;
    projected_0[i32(116)] = _S202;
    projected_0[i32(117)] = _S202;
    projected_0[i32(118)] = _S202;
    projected_0[i32(119)] = _S202;
    projected_0[i32(120)] = _S202;
    projected_0[i32(121)] = _S202;
    projected_0[i32(122)] = _S202;
    projected_0[i32(123)] = _S202;
    projected_0[i32(124)] = _S202;
    projected_0[i32(125)] = _S202;
    projected_0[i32(126)] = _S202;
    projected_0[i32(127)] = _S202;
    projected_0[i32(128)] = _S202;
    projected_0[i32(129)] = _S202;
    projected_0[i32(130)] = _S202;
    projected_0[i32(131)] = _S202;
    projected_0[i32(132)] = _S202;
    projected_0[i32(133)] = _S202;
    projected_0[i32(134)] = _S202;
    projected_0[i32(135)] = _S202;
    projected_0[i32(136)] = _S202;
    projected_0[i32(137)] = _S202;
    projected_0[i32(138)] = _S202;
    projected_0[i32(139)] = _S202;
    projected_0[i32(140)] = _S202;
    projected_0[i32(141)] = _S202;
    projected_0[i32(142)] = _S202;
    projected_0[i32(143)] = _S202;
    projected_0[i32(144)] = _S202;
    projected_0[i32(145)] = _S202;
    projected_0[i32(146)] = _S202;
    projected_0[i32(147)] = _S202;
    projected_0[i32(148)] = _S202;
    projected_0[i32(149)] = _S202;
    projected_0[i32(150)] = _S202;
    projected_0[i32(151)] = _S202;
    projected_0[i32(152)] = _S202;
    projected_0[i32(153)] = _S202;
    projected_0[i32(154)] = _S202;
    projected_0[i32(155)] = _S202;
    projected_0[i32(156)] = _S202;
    projected_0[i32(157)] = _S202;
    projected_0[i32(158)] = _S202;
    projected_0[i32(159)] = _S202;
    projected_0[i32(160)] = _S202;
    projected_0[i32(161)] = _S202;
    projected_0[i32(162)] = _S202;
    projected_0[i32(163)] = _S202;
    projected_0[i32(164)] = _S202;
    projected_0[i32(165)] = _S202;
    projected_0[i32(166)] = _S202;
    projected_0[i32(167)] = _S202;
    projected_0[i32(168)] = _S202;
    projected_0[i32(169)] = _S202;
    projected_0[i32(170)] = _S202;
    projected_0[i32(171)] = _S202;
    projected_0[i32(172)] = _S202;
    projected_0[i32(173)] = _S202;
    projected_0[i32(174)] = _S202;
    projected_0[i32(175)] = _S202;
    projected_0[i32(176)] = _S202;
    projected_0[i32(177)] = _S202;
    projected_0[i32(178)] = _S202;
    projected_0[i32(179)] = _S202;
    projected_0[i32(180)] = _S202;
    projected_0[i32(181)] = _S202;
    projected_0[i32(182)] = _S202;
    projected_0[i32(183)] = _S202;
    projected_0[i32(184)] = _S202;
    projected_0[i32(185)] = _S202;
    projected_0[i32(186)] = _S202;
    projected_0[i32(187)] = _S202;
    projected_0[i32(188)] = _S202;
    projected_0[i32(189)] = _S202;
    projected_0[i32(190)] = _S202;
    projected_0[i32(191)] = _S202;
    projected_0[i32(192)] = _S202;
    projected_0[i32(193)] = _S202;
    projected_0[i32(194)] = _S202;
    projected_0[i32(195)] = _S202;
    projected_0[i32(196)] = _S202;
    projected_0[i32(197)] = _S202;
    projected_0[i32(198)] = _S202;
    projected_0[i32(199)] = _S202;
    projected_0[i32(200)] = _S202;
    projected_0[i32(201)] = _S202;
    projected_0[i32(202)] = _S202;
    projected_0[i32(203)] = _S202;
    projected_0[i32(204)] = _S202;
    projected_0[i32(205)] = _S202;
    projected_0[i32(206)] = _S202;
    projected_0[i32(207)] = _S202;
    projected_0[i32(208)] = _S202;
    projected_0[i32(209)] = _S202;
    projected_0[i32(210)] = _S202;
    projected_0[i32(211)] = _S202;
    projected_0[i32(212)] = _S202;
    projected_0[i32(213)] = _S202;
    projected_0[i32(214)] = _S202;
    projected_0[i32(215)] = _S202;
    projected_0[i32(216)] = _S202;
    projected_0[i32(217)] = _S202;
    projected_0[i32(218)] = _S202;
    projected_0[i32(219)] = _S202;
    projected_0[i32(220)] = _S202;
    projected_0[i32(221)] = _S202;
    projected_0[i32(222)] = _S202;
    projected_0[i32(223)] = _S202;
    projected_0[i32(224)] = _S202;
    projected_0[i32(225)] = _S202;
    projected_0[i32(226)] = _S202;
    projected_0[i32(227)] = _S202;
    projected_0[i32(228)] = _S202;
    projected_0[i32(229)] = _S202;
    projected_0[i32(230)] = _S202;
    projected_0[i32(231)] = _S202;
    projected_0[i32(232)] = _S202;
    projected_0[i32(233)] = _S202;
    projected_0[i32(234)] = _S202;
    projected_0[i32(235)] = _S202;
    projected_0[i32(236)] = _S202;
    projected_0[i32(237)] = _S202;
    projected_0[i32(238)] = _S202;
    projected_0[i32(239)] = _S202;
    projected_0[i32(240)] = _S202;
    projected_0[i32(241)] = _S202;
    projected_0[i32(242)] = _S202;
    projected_0[i32(243)] = _S202;
    projected_0[i32(244)] = _S202;
    projected_0[i32(245)] = _S202;
    projected_0[i32(246)] = _S202;
    projected_0[i32(247)] = _S202;
    projected_0[i32(248)] = _S202;
    projected_0[i32(249)] = _S202;
    projected_0[i32(250)] = _S202;
    projected_0[i32(251)] = _S202;
    projected_0[i32(252)] = _S202;
    projected_0[i32(253)] = _S202;
    projected_0[i32(254)] = _S202;
    projected_0[i32(255)] = _S202;
    var _S203 : bool = (V_0.dims_0.w) == 3.0f;
    var _S204 : vec2<f32> = march_0(t0_5, t1_5, gStep_0);
    var acc_4 : vec4<f32> = _S201;
    var lastProjected_0 : i32 = i32(-1);
    var i_9 : i32 = i32(0);
    loop
    {
        var _S205 : bool;
        if((i_9 < i32(_S204.y)))
        {
            _S205 = ((t0_5 + (f32(i_9) + 0.5f) * _S204.x) < t1_5);
        }
        else
        {
            _S205 = false;
        }
        var _S206 : bool;
        if(_S205)
        {
            _S206 = ((acc_4.w) < 0.99500000476837158f);
        }
        else
        {
            _S206 = false;
        }
        if(_S206)
        {
        }
        else
        {
            break;
        }
        var _S207 : f32 = _S204.x;
        var _S208 : vec3<f32> = at_0(t0_5 + (f32(i_9) + 0.5f) * _S207);
        var _S209 : vec3<f32> = texCoord_0(_S208);
        var _S210 : vec4<f32> = samp_0(voxelsId_0(), _S209, true);
        var _S211 : i32 = select(i32(-1), i32(0), ((V_0.iso_0.z) > 0.0f));
        if(_S203)
        {
            var _S212 : i32 = segmentAt_0(_S209);
            if(!segmentOn_0(_S212))
            {
                i_9 = i_9 + i32(1);
                continue;
            }
            var _S213 : bool;
            if((_S212 >= i32(0)))
            {
                _S213 = (f32(_S212) < (V_0.iso_0.z));
            }
            else
            {
                _S213 = false;
            }
            var style_1 : i32 = select(i32(-1), _S212, _S213);
            var _S214 : bool;
            if((style_1 >= i32(0)))
            {
                _S214 = u32(sv_0(style_1, u32(0)).x) == u32(6);
            }
            else
            {
                _S214 = false;
            }
            var _S215 : bool;
            if(_S214)
            {
                _S215 = ((sv_0(style_1, u32(0)).y) > 0.0f);
            }
            else
            {
                _S215 = false;
            }
            if(_S215)
            {
                var _S216 : Proj_0 = projected_0[_S212];
                projectSample_0(style_1, &(_S216), _S210);
                projected_0[_S212] = _S216;
                lastProjected_0 = max(lastProjected_0, _S212);
                i_9 = i_9 + i32(1);
                continue;
            }
            style_0 = style_1;
        }
        else
        {
            style_0 = _S211;
        }
        gDensity_0 = i32(-1);
        if((style_0 >= i32(0)))
        {
            gDensity_0 = styles_0[style_0].density_0;
        }
        var _S217 : vec4<f32> = applyStyle_0(style_0, _S208, _S209, _S210);
        acc_4 = over_0(acc_4, _S217, 1.0f - pow(1.0f - clamp(_S217.w, 0.0f, 1.0f), _S207 / gRefStep_0));
        i_9 = i_9 + i32(1);
    }
    style_0 = i32(0);
    loop
    {
        if((style_0 <= lastProjected_0))
        {
        }
        else
        {
            break;
        }
        var _S218 : i32 = style_0;
        if(((projected_0[_S218].count_1) > 0.0f))
        {
            var _S219 : vec4<f32> = projectResult_0(style_0, projected_0[_S218]);
            acc_4 = over_0(acc_4, _S219, _S219.w);
        }
        style_0 = style_0 + i32(1);
    }
    return finish_0(acc_4);
}

fn shade_0( pos_0 : vec2<f32>) -> vec4<f32>
{
    var _S220 : f32 = (pos_0.x - V_0.region_0.x) / V_0.region_0.z * 2.0f - 1.0f;
    var _S221 : f32 = V_0.region_0.w;
    var _S222 : f32 = (V_0.region_0.y + _S221 - pos_0.y) / _S221 * 2.0f - 1.0f;
    var _S223 : f32 = storedDepth_0(vec2<i32>(pos_0), i32(0));
    if((_S223 >= 1.0f))
    {
        discard;
    }
    var _S224 : vec4<f32> = (((mat4x4<f32>(V_0.invVP_0.data_0[i32(0)][i32(0)], V_0.invVP_0.data_0[i32(0)][i32(1)], V_0.invVP_0.data_0[i32(0)][i32(2)], V_0.invVP_0.data_0[i32(0)][i32(3)], V_0.invVP_0.data_0[i32(1)][i32(0)], V_0.invVP_0.data_0[i32(1)][i32(1)], V_0.invVP_0.data_0[i32(1)][i32(2)], V_0.invVP_0.data_0[i32(1)][i32(3)], V_0.invVP_0.data_0[i32(2)][i32(0)], V_0.invVP_0.data_0[i32(2)][i32(1)], V_0.invVP_0.data_0[i32(2)][i32(2)], V_0.invVP_0.data_0[i32(2)][i32(3)], V_0.invVP_0.data_0[i32(3)][i32(0)], V_0.invVP_0.data_0[i32(3)][i32(1)], V_0.invVP_0.data_0[i32(3)][i32(2)], V_0.invVP_0.data_0[i32(3)][i32(3)])) * (vec4<f32>(_S220, _S222, 1.0f, 1.0f))));
    var _S225 : vec4<f32> = (((mat4x4<f32>(V_0.invVP_0.data_0[i32(0)][i32(0)], V_0.invVP_0.data_0[i32(0)][i32(1)], V_0.invVP_0.data_0[i32(0)][i32(2)], V_0.invVP_0.data_0[i32(0)][i32(3)], V_0.invVP_0.data_0[i32(1)][i32(0)], V_0.invVP_0.data_0[i32(1)][i32(1)], V_0.invVP_0.data_0[i32(1)][i32(2)], V_0.invVP_0.data_0[i32(1)][i32(3)], V_0.invVP_0.data_0[i32(2)][i32(0)], V_0.invVP_0.data_0[i32(2)][i32(1)], V_0.invVP_0.data_0[i32(2)][i32(2)], V_0.invVP_0.data_0[i32(2)][i32(3)], V_0.invVP_0.data_0[i32(3)][i32(0)], V_0.invVP_0.data_0[i32(3)][i32(1)], V_0.invVP_0.data_0[i32(3)][i32(2)], V_0.invVP_0.data_0[i32(3)][i32(3)])) * (vec4<f32>(_S220, _S222, _S223, 1.0f))));
    var _S226 : vec3<f32> = (((mat4x4<f32>(V_0.invWorld_0.data_0[i32(0)][i32(0)], V_0.invWorld_0.data_0[i32(0)][i32(1)], V_0.invWorld_0.data_0[i32(0)][i32(2)], V_0.invWorld_0.data_0[i32(0)][i32(3)], V_0.invWorld_0.data_0[i32(1)][i32(0)], V_0.invWorld_0.data_0[i32(1)][i32(1)], V_0.invWorld_0.data_0[i32(1)][i32(2)], V_0.invWorld_0.data_0[i32(1)][i32(3)], V_0.invWorld_0.data_0[i32(2)][i32(0)], V_0.invWorld_0.data_0[i32(2)][i32(1)], V_0.invWorld_0.data_0[i32(2)][i32(2)], V_0.invWorld_0.data_0[i32(2)][i32(3)], V_0.invWorld_0.data_0[i32(3)][i32(0)], V_0.invWorld_0.data_0[i32(3)][i32(1)], V_0.invWorld_0.data_0[i32(3)][i32(2)], V_0.invWorld_0.data_0[i32(3)][i32(3)])) * (vec4<f32>(_S224.xyz / vec3<f32>(_S224.w), 1.0f)))).xyz;
    var _S227 : vec3<f32> = (((mat4x4<f32>(V_0.invWorld_0.data_0[i32(0)][i32(0)], V_0.invWorld_0.data_0[i32(0)][i32(1)], V_0.invWorld_0.data_0[i32(0)][i32(2)], V_0.invWorld_0.data_0[i32(0)][i32(3)], V_0.invWorld_0.data_0[i32(1)][i32(0)], V_0.invWorld_0.data_0[i32(1)][i32(1)], V_0.invWorld_0.data_0[i32(1)][i32(2)], V_0.invWorld_0.data_0[i32(1)][i32(3)], V_0.invWorld_0.data_0[i32(2)][i32(0)], V_0.invWorld_0.data_0[i32(2)][i32(1)], V_0.invWorld_0.data_0[i32(2)][i32(2)], V_0.invWorld_0.data_0[i32(2)][i32(3)], V_0.invWorld_0.data_0[i32(3)][i32(0)], V_0.invWorld_0.data_0[i32(3)][i32(1)], V_0.invWorld_0.data_0[i32(3)][i32(2)], V_0.invWorld_0.data_0[i32(3)][i32(3)])) * (_S225))).xyz;
    var _S228 : f32 = _S225.w;
    var _S229 : bool = _S228 != 0.0f;
    var direction_0 : vec3<f32>;
    if(_S229)
    {
        direction_0 = (((mat4x4<f32>(V_0.invWorld_0.data_0[i32(0)][i32(0)], V_0.invWorld_0.data_0[i32(0)][i32(1)], V_0.invWorld_0.data_0[i32(0)][i32(2)], V_0.invWorld_0.data_0[i32(0)][i32(3)], V_0.invWorld_0.data_0[i32(1)][i32(0)], V_0.invWorld_0.data_0[i32(1)][i32(1)], V_0.invWorld_0.data_0[i32(1)][i32(2)], V_0.invWorld_0.data_0[i32(1)][i32(3)], V_0.invWorld_0.data_0[i32(2)][i32(0)], V_0.invWorld_0.data_0[i32(2)][i32(1)], V_0.invWorld_0.data_0[i32(2)][i32(2)], V_0.invWorld_0.data_0[i32(2)][i32(3)], V_0.invWorld_0.data_0[i32(3)][i32(0)], V_0.invWorld_0.data_0[i32(3)][i32(1)], V_0.invWorld_0.data_0[i32(3)][i32(2)], V_0.invWorld_0.data_0[i32(3)][i32(3)])) * (vec4<f32>(_S225.xyz / vec3<f32>(_S228), 1.0f)))).xyz - _S226;
    }
    else
    {
        direction_0 = _S227;
    }
    var _S230 : vec3<f32> = V_0.dims_0.xyz / vec3<f32>(textures_0[voxelsId_0()].dims_1);
    gSpacing_0 = _S230;
    var _S231 : f32 = max(9.99999997475242708e-07f, min(abs(_S230.x), min(abs(_S230.y), abs(_S230.z))));
    gRefStep_0 = _S231;
    gStep_0 = _S231;
    var _S232 : vec3<f32> = safeNormalize_0(direction_0);
    gDir_0 = _S232;
    gOrigin_0 = _S226;
    gDensity_0 = i32(-1);
    var t0_6 : f32 = 0.0f;
    var t1_6 : f32 = 0.0f;
    var _S233 : bool = rayBox_0(_S226, _S232, &(t0_6), &(t1_6));
    if(!_S233)
    {
        discard;
    }
    t0_6 = max(t0_6, 0.0f);
    if(_S229)
    {
        t1_6 = min(t1_6, length(direction_0));
    }
    if((t1_6 <= t0_6))
    {
        discard;
    }
    gView_0 = - gDir_0;
    var c_9 : vec4<f32>;
    if((V_0.dims_0.w) == 2.0f)
    {
        var _S234 : vec4<f32> = isoSurfaces_0(t0_6, t1_6);
        c_9 = _S234;
    }
    else
    {
        var _S235 : bool;
        if((V_0.dims_0.w) == 1.0f)
        {
            _S235 = u32(sv_0(i32(0), u32(0)).x) == u32(6);
        }
        else
        {
            _S235 = false;
        }
        if(_S235)
        {
            _S235 = ((sv_0(i32(0), u32(0)).y) > 0.0f);
        }
        else
        {
            _S235 = false;
        }
        if(_S235)
        {
            var _S236 : vec4<f32> = project_0(i32(0), t0_6, t1_6);
            c_9 = _S236;
        }
        else
        {
            var _S237 : vec4<f32> = composite_0(t0_6, t1_6);
            c_9 = _S237;
        }
    }
    if(((c_9.w) < 0.0039215688593685627f))
    {
        discard;
    }
    return c_9;
}

struct pixelOutput_0
{
    @location(0) output_1 : vec4<f32>,
};

@fragment
fn fs(@builtin(position) pos_1 : vec4<f32>, @builtin(sample_index) k_7 : u32) -> pixelOutput_0
{
    var _S238 : vec2<f32> = floor(pos_1.xy);
    var _S239 : vec4<f32> = stored_0(vec2<i32>(_S238), i32(k_7));
    var _S240 : vec4<f32> = shade_0(_S238 + vec2<f32>(0.5f));
    var _S241 : vec3<f32> = _S239.xyz;
    var _S242 : f32 = _S240.w;
    var _S243 : f32 = _S239.w;
    var _S244 : pixelOutput_0 = pixelOutput_0( vec4<f32>(_S241 + (_S240.xyz - _S241) * vec3<f32>(_S242), _S243 + _S242 * (1.0f - _S243)) );
    return _S244;
}

