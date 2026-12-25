@binding(8) @group(0) var previous_0 : texture_2d<f32>;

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
@binding(2) @group(0) var depthTex_0 : texture_depth_2d;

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
    var _S2 : vec3<i32> = vec3<i32>(pixel_0, i32(0));
    return (textureLoad((previous_0), ((_S2)).xy, ((_S2)).z));
}

fn storedDepth_0( pixel_1 : vec2<i32>,  k_1 : i32) -> f32
{
    var _S3 : vec3<i32> = vec3<i32>(pixel_1, i32(0));
    return (textureLoad((depthTex_0), ((_S3)).xy, ((_S3)).z));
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
    var _S4 : f32 = length(v_1);
    return select(vec3<f32>(0.0f), v_1 / vec3<f32>(_S4), (_S4 > 0.0f));
}

var<private> gDir_0 : vec3<f32>;

var<private> gOrigin_0 : vec3<f32>;

var<private> gDensity_0 : i32;

fn rayBox_0( o_0 : vec3<f32>,  d_0 : vec3<f32>,  t0_0 : ptr<function, f32>,  t1_0 : ptr<function, f32>) -> bool
{
    (*t0_0) = -1.00000001504746622e+30f;
    (*t1_0) = 1.00000001504746622e+30f;
    var _S5 : vec3<f32> = - V_0.dims_0.xyz / vec3<f32>(2.0f);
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
        var _S6 : i32 = a_1;
        if(((abs(d_0[a_1])) < 9.999999960041972e-13f))
        {
            var _S7 : i32 = a_1;
            var _S8 : i32 = a_1;
            var _S9 : bool;
            if(((o_0[a_1]) < (_S5[a_1])))
            {
                _S9 = true;
            }
            else
            {
                _S9 = ((o_0[_S7]) > (- _S5[_S8]));
            }
            if(_S9)
            {
                return false;
            }
            a_1 = a_1 + i32(1);
            continue;
        }
        var ta_0 : f32 = (_S5[a_1] - o_0[a_1]) / d_0[_S6];
        var tb_0 : f32 = (- _S5[a_1] - o_0[a_1]) / d_0[_S6];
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
    var _S10 : vec3<f32> = V_0.dims_0.xyz;
    return select(vec3<f32>(0.5f), p_0 / _S10 + vec3<f32>(0.5f), _S10 != vec3<f32>(0.0f));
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
    var _S11 : vec4<f32> = round(texel_0 * vec4<f32>(255.0f));
    return (vec4<f32>((vec4<u32>(_S11) << (vec4<u32>(u32(8))))) + _S11 * vec4<f32>(1.0039216279983521f)) * vec4<f32>(1.52587890625e-05f);
}

fn texel_1( t_1 : ptr<function, VTex_std430_0>,  i_2 : vec3<i32>) -> vec4<f32>
{
    var _S12 : vec3<u32> = vec3<u32>(clamp(i_2, vec3<i32>(i32(0)), vec3<i32>((*t_1).dims_1) - vec3<i32>(i32(1))));
    var _S13 : u32 = (*t_1).base_0 + _S12.x + (*t_1).dims_1.x * (_S12.y + (*t_1).dims_1.y * _S12.z);
    var _S14 : vec3<u32> = vec3<u32>(size_0(atlas_0));
    var _S15 : u32 = _S14.x;
    var _S16 : u32 = _S13 / _S15;
    var _S17 : u32 = _S13 % _S15;
    var _S18 : u32 = _S14.y;
    var _S19 : u32 = _S16 % _S18;
    var _S20 : vec2<i32> = vec2<i32>(vec2<u32>(_S17, _S19));
    var _S21 : u32 = _S16 / _S18;
    var _S22 : vec4<i32> = vec4<i32>(_S20, i32(_S21), i32(0));
    return unormBytes_0((textureLoad((atlas_0), ((_S22)).xy, i32(((_S22)).z), ((_S22)).w)));
}

fn samp_0( i_3 : i32,  stp_0 : vec3<f32>,  interpolate_0 : bool) -> vec4<f32>
{
    var _S23 : VTex_std430_0 = textures_0[i_3];
    var _S24 : vec3<f32> = clamp(stp_0, vec3<f32>(-1.0f), vec3<f32>(2.0f)) * vec3<f32>(_S23.dims_1);
    if(!interpolate_0)
    {
        var _S25 : vec4<f32> = texel_1(&(_S23), vec3<i32>(floor(_S24)));
        return _S25;
    }
    var _S26 : vec3<f32> = _S24 - vec3<f32>(0.5f);
    var _S27 : vec3<f32> = floor(_S26);
    var _S28 : vec3<i32> = vec3<i32>(_S27);
    var _S29 : vec3<f32> = _S26 - _S27;
    var _S30 : vec4<f32> = vec4<f32>(0.0f);
    var k_2 : i32 = i32(0);
    var sum_0 : vec4<f32> = _S30;
    loop
    {
        if((k_2 < i32(8)))
        {
        }
        else
        {
            break;
        }
        var _S31 : vec3<i32> = vec3<i32>((k_2 & (i32(1))), (((k_2 >> (u32(1)))) & (i32(1))), (((k_2 >> (u32(2)))) & (i32(1))));
        var _S32 : vec3<f32> = select(vec3<f32>(1.0f) - _S29, _S29, _S31 == vec3<i32>(i32(1)));
        var _S33 : vec4<f32> = texel_1(&(_S23), _S28 + _S31);
        var sum_1 : vec4<f32> = sum_0 + _S33 * vec4<f32>((_S32.x * _S32.y * _S32.z));
        k_2 = k_2 + i32(1);
        sum_0 = sum_1;
    }
    return sum_0;
}

fn scalar_0( stp_1 : vec3<f32>) -> f32
{
    var _S34 : vec4<f32> = samp_0(voxelsId_0(), stp_1, true);
    return _S34.x;
}

fn march_0( t0_1 : f32,  t1_1 : f32,  spacing_0 : f32) -> vec2<f32>
{
    var _S35 : f32 = t1_1 - t0_1;
    var _S36 : bool;
    if(!(_S35 > 0.0f))
    {
        _S36 = true;
    }
    else
    {
        _S36 = !(spacing_0 > 0.0f);
    }
    if(_S36)
    {
        return vec2<f32>(1.0f, 0.0f);
    }
    var _S37 : f32 = ceil(_S35 / spacing_0);
    if(!(_S37 <= 6.5536e+04f))
    {
        return vec2<f32>(_S35 / 6.5536e+04f, 6.5536e+04f);
    }
    return vec2<f32>(spacing_0, _S37);
}

fn elements_0() -> u32
{
    var _S38 : vec2<u32> = vec2<u32>(arrayLength(&textures_0), 32);
    return _S38.x;
}

fn texOk_0( i_4 : i32) -> bool
{
    var _S39 : bool;
    if((i_4 >= i32(0)))
    {
        var _S40 : u32 = u32(i_4);
        var _S41 : u32 = elements_0();
        _S39 = (_S40 < _S41);
    }
    else
    {
        _S39 = false;
    }
    if(_S39)
    {
        _S39 = (textures_0[i_4].dims_1.x) != u32(0);
    }
    else
    {
        _S39 = false;
    }
    return _S39;
}

fn vecTexOk_0( i_5 : i32) -> bool
{
    var _S42 : bool;
    if(texOk_0(i_5))
    {
        _S42 = ((textures_0[i_5].components_0) >= u32(3));
    }
    else
    {
        _S42 = false;
    }
    return _S42;
}

fn gradient_0( stp_2 : vec3<f32>) -> vec3<f32>
{
    var _S43 : i32 = i32(V_0.ids_0.y);
    if(vecTexOk_0(_S43))
    {
        var _S44 : vec4<f32> = samp_0(_S43, stp_2, true);
        return _S44.xyz * vec3<f32>(2.0f) - vec3<f32>(1.0f);
    }
    var _S45 : vec3<f32> = vec3<f32>(1.0f) / vec3<f32>(textures_0[voxelsId_0()].dims_1);
    var _S46 : vec3<f32> = vec3<f32>(_S45.x, 0.0f, 0.0f);
    var _S47 : f32 = scalar_0(stp_2 + _S46);
    var _S48 : f32 = scalar_0(stp_2 - _S46);
    var _S49 : f32 = _S47 - _S48;
    var _S50 : vec3<f32> = vec3<f32>(0.0f, _S45.y, 0.0f);
    var _S51 : f32 = scalar_0(stp_2 + _S50);
    var _S52 : f32 = scalar_0(stp_2 - _S50);
    var _S53 : f32 = _S51 - _S52;
    var _S54 : vec3<f32> = vec3<f32>(0.0f, 0.0f, _S45.z);
    var _S55 : f32 = scalar_0(stp_2 + _S54);
    var _S56 : f32 = scalar_0(stp_2 - _S54);
    return vec3<f32>(_S49, _S53, _S55 - _S56) * vec3<f32>(0.5f);
}

fn sv_0( s_0 : i32,  k_3 : u32) -> vec4<f32>
{
    return styles_0[s_0].v_0[k_3];
}

fn opacityMap_0( s_1 : i32,  voxel_0 : vec4<f32>,  c_0 : vec4<f32>) -> vec4<f32>
{
    var _S57 : i32 = i32(sv_0(s_1, u32(0)).w);
    if(!texOk_0(_S57))
    {
        return vec4<f32>(c_0.xyz, voxel_0.x);
    }
    var _S58 : VTex_std430_0 = textures_0[voxelsId_0()];
    var _S59 : f32 = voxel_0.x;
    var comp_0 : vec3<f32> = vec3<f32>(_S59, 0.0f, 0.0f);
    if((_S58.components_0) == u32(2))
    {
        comp_0[i32(1)] = voxel_0.w;
    }
    if(((_S58.components_0) >= u32(3)))
    {
        comp_0 = vec3<f32>(_S59, voxel_0.y, voxel_0.z);
    }
    var _S60 : vec4<f32> = samp_0(_S57, vec3<f32>(comp_0.x, select(0.5f, comp_0.y, ((textures_0[_S57].dims_1.y) > u32(1))), select(0.5f, comp_0.z, ((textures_0[_S57].dims_1.z) > u32(1)))), true);
    return _S60;
}

fn power_0( x_0 : f32,  y_0 : f32) -> f32
{
    return select(pow(x_0, y_0), 1.0f, y_0 == 0.0f);
}

fn normalAt_0( s_2 : i32,  stp_3 : vec3<f32>) -> vec3<f32>
{
    var _S61 : i32 = i32(sv_0(s_2, u32(0)).z);
    if(vecTexOk_0(_S61))
    {
        var _S62 : vec4<f32> = samp_0(_S61, stp_3, true);
        return safeNormalize_0(_S62.xyz * vec3<f32>(2.0f) - vec3<f32>(1.0f));
    }
    var _S63 : vec3<f32> = gradient_0(stp_3);
    if(((length(_S63)) < 9.99999997475242708e-07f))
    {
        return vec3<f32>(0.0f);
    }
    return - safeNormalize_0(_S63 / gSpacing_0);
}

fn toHsv_0( c_1 : vec3<f32>) -> vec3<f32>
{
    var _S64 : f32 = c_1.x;
    var _S65 : f32 = c_1.y;
    var _S66 : f32 = c_1.z;
    var _S67 : f32 = max(_S64, max(_S65, _S66));
    var _S68 : f32 = _S67 - min(_S64, min(_S65, _S66));
    var h_1 : f32;
    if((_S68 > 0.0f))
    {
        if(_S67 == _S64)
        {
            var h_2 : f32 = (_S65 - _S66) / _S68;
            h_1 = h_2 - 6.0f * trunc(h_2 / 6.0f);
        }
        else
        {
            if(_S67 == _S65)
            {
                h_1 = (_S66 - _S64) / _S68 + 2.0f;
            }
            else
            {
                h_1 = (_S64 - _S65) / _S68 + 4.0f;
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
    return vec3<f32>(h_1, select(0.0f, _S68 / _S67, (_S67 > 0.0f)), _S67);
}

fn fromHsv_0( h_4 : f32,  s_3 : f32,  v_2 : f32) -> vec3<f32>
{
    var _S69 : f32 = v_2 * s_3;
    var _S70 : f32 = h_4 * 6.0f;
    var _S71 : f32 = _S69 * (1.0f - abs(_S70 - 2.0f * trunc(_S70 / 2.0f) - 1.0f));
    var _S72 : vec3<f32> = vec3<f32>(_S69, 0.0f, _S71);
    var rgb_0 : vec3<f32>;
    if((_S70 < 1.0f))
    {
        rgb_0 = vec3<f32>(_S69, _S71, 0.0f);
    }
    else
    {
        if((_S70 < 2.0f))
        {
            rgb_0 = vec3<f32>(_S71, _S69, 0.0f);
        }
        else
        {
            if((_S70 < 3.0f))
            {
                rgb_0 = vec3<f32>(0.0f, _S69, _S71);
            }
            else
            {
                if((_S70 < 4.0f))
                {
                    rgb_0 = vec3<f32>(0.0f, _S71, _S69);
                }
                else
                {
                    if((_S70 < 5.0f))
                    {
                        rgb_0 = vec3<f32>(_S71, 0.0f, _S69);
                    }
                    else
                    {
                        rgb_0 = _S72;
                    }
                }
            }
        }
    }
    return rgb_0 + vec3<f32>((v_2 - _S69));
}

fn cartoonMix_0( par_0 : vec4<f32>,  orth_0 : vec4<f32>,  w_1 : f32) -> vec4<f32>
{
    var _S73 : vec3<f32> = toHsv_0(par_0.xyz);
    var a_2 : vec3<f32> = _S73;
    var b_0 : vec3<f32> = toHsv_0(orth_0.xyz);
    if((_S73.y) == 0.0f)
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
    var _S74 : f32 = par_0.w;
    return vec4<f32>(fromHsv_0(h_6, a_2.y + w_1 * (b_0.y - a_2.y), a_2.z + w_1 * (b_0.z - a_2.z)), _S74 + w_1 * (orth_0.w - _S74));
}

fn spotAngle_0( axis_0 : vec3<f32>,  fromLight_0 : vec3<f32>,  d_1 : f32) -> f32
{
    var _S75 : f32 = length(axis_0);
    var _S76 : f32 = clamp(dot(axis_0 / vec3<f32>(select(1.0f, _S75, (_S75 > 9.999999960041972e-13f))), fromLight_0) / d_1, -1.0f, 1.0f);
    return atan2(sqrt((1.0f - _S76) * (1.0f + _S76)), _S76);
}

fn fogged_0( c_2 : vec3<f32>,  world_1 : vec3<f32>) -> vec3<f32>
{
    var _S77 : f32 = V_0.eye_0.w;
    var _S78 : bool;
    if((V_0.fog_0.w) == 0.0f)
    {
        _S78 = true;
    }
    else
    {
        _S78 = (_S77 <= 0.0f);
    }
    if(_S78)
    {
        return c_2;
    }
    var _S79 : f32 = length(world_1 - V_0.eye_0.xyz);
    var f_0 : f32;
    if((_S79 < _S77))
    {
        var _S80 : f32 = _S77 - _S79;
        f_0 = select(_S80 / _S77, exp(- _S79 / _S80), (V_0.fog_0.w) == 2.0f);
    }
    else
    {
        f_0 = 0.0f;
    }
    return c_2 * vec3<f32>(f_0) + V_0.fog_0.xyz * vec3<f32>((1.0f - f_0));
}

fn toLight_0( _S81 : i32,  _S82 : vec3<f32>) -> vec3<f32>
{
    if((lights_0[_S81].a_0.x) == 0.0f)
    {
        return lights_0[_S81].ldir_0.xyz;
    }
    return safeNormalize_0(lights_0[_S81].lpos_0.xyz - _S82);
}

fn falloff_0( _S83 : i32,  _S84 : vec3<f32>) -> f32
{
    var _S85 : vec4<f32> = lights_0[_S83].a_0;
    var _S86 : f32 = lights_0[_S83].a_0.x;
    if(_S86 == 0.0f)
    {
        return 1.0f;
    }
    var _S87 : mat3x3<f32> = mat3x3<f32>(lights_0[_S83].worldToFalloff_0.data_1[i32(0)][i32(0)], lights_0[_S83].worldToFalloff_0.data_1[i32(0)][i32(1)], lights_0[_S83].worldToFalloff_0.data_1[i32(0)][i32(2)], lights_0[_S83].worldToFalloff_0.data_1[i32(1)][i32(0)], lights_0[_S83].worldToFalloff_0.data_1[i32(1)][i32(1)], lights_0[_S83].worldToFalloff_0.data_1[i32(1)][i32(2)], lights_0[_S83].worldToFalloff_0.data_1[i32(2)][i32(0)], lights_0[_S83].worldToFalloff_0.data_1[i32(2)][i32(1)], lights_0[_S83].worldToFalloff_0.data_1[i32(2)][i32(2)]);
    var _S88 : vec3<f32> = (((_S87) * (_S84 - lights_0[_S83].wpos_0.xyz)));
    var _S89 : f32 = length(_S88);
    if((_S89 > (_S85.w)))
    {
        return 0.0f;
    }
    var f_1 : f32 = 1.0f / max(lights_0[_S83].atten_0.x + lights_0[_S83].atten_0.y * _S89 + lights_0[_S83].atten_0.z * _S89 * _S89, 1.0f);
    var _S90 : bool;
    if(_S86 == 2.0f)
    {
        _S90 = (_S89 > 0.0f);
    }
    else
    {
        _S90 = false;
    }
    var f_2 : f32;
    if(_S90)
    {
        var _S91 : f32 = spotAngle_0((((_S87) * (lights_0[_S83].wdir_0.xyz))), _S88, _S89);
        var _S92 : f32 = lights_0[_S83].color_0.w;
        var _S93 : f32 = lights_0[_S83].ldir_0.w;
        if((_S91 >= _S93))
        {
            return 0.0f;
        }
        if((_S91 > _S92))
        {
            _S90 = (_S93 > _S92);
        }
        else
        {
            _S90 = false;
        }
        if(_S90)
        {
            f_2 = f_1 * ((_S91 - _S93) / (_S92 - _S93));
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

fn lightDistance_0( _S94 : i32,  _S95 : vec3<f32>) -> f32
{
    if((lights_0[_S94].a_0.x) == 0.0f)
    {
        return 1.00000001504746622e+30f;
    }
    return length(lights_0[_S94].lpos_0.xyz - _S95);
}

fn shadowTransmittance_0( _S96 : i32,  _S97 : vec3<f32>) -> f32
{
    var _S98 : vec3<f32> = toLight_0(_S96, _S97);
    var t0_2 : f32 = 0.0f;
    var t1_2 : f32 = 0.0f;
    var _S99 : bool = rayBox_0(_S97, _S98, &(t0_2), &(t1_2));
    if(!_S99)
    {
        return 1.0f;
    }
    var _S100 : f32 = min(t1_2, lightDistance_0(_S96, _S97));
    t1_2 = _S100;
    var _S101 : vec2<f32> = march_0(0.0f, _S100, gStep_0 * 2.0f);
    var i_6 : i32 = i32(1);
    var trans_0 : f32 = 1.0f;
    loop
    {
        var _S102 : bool;
        if((i_6 < i32(_S101.y)))
        {
            _S102 = (trans_0 > 0.004999999888241291f);
        }
        else
        {
            _S102 = false;
        }
        if(_S102)
        {
        }
        else
        {
            break;
        }
        var _S103 : f32 = _S101.x;
        var _S104 : vec4<f32> = samp_0(voxelsId_0(), texCoord_0(_S97 + _S98 * vec3<f32>((f32(i_6) * _S103))), true);
        var c_3 : vec4<f32> = _S104;
        if((gDensity_0 >= i32(0)))
        {
            var _S105 : vec4<f32> = opacityMap_0(gDensity_0, _S104, c_3);
            c_3 = _S105;
        }
        else
        {
            if((V_0.dims_0.w) == 2.0f)
            {
                c_3[i32(3)] = _S104.x;
            }
        }
        var trans_1 : f32 = trans_0 * pow(1.0f - clamp(c_3.w, 0.0f, 1.0f), _S103 / gRefStep_0);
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
    var _S106 : u32 = u32(sv_0(s_4, u32(0)).x);
    if(_S106 == u32(1))
    {
        var _S107 : vec4<f32> = opacityMap_0(s_4, voxel_1, c_4);
        return _S107;
    }
    if(_S106 == u32(2))
    {
        var _S108 : vec3<f32> = vec3<f32>(1.0f) / vec3<f32>(textures_0[voxelsId_0()].dims_1);
        var _S109 : f32 = scalar_0(stp_4);
        var _S110 : f32 = scalar_0(stp_4 + vec3<f32>(_S108.x, 0.0f, 0.0f));
        var _S111 : f32 = _S110 - _S109;
        var _S112 : f32 = scalar_0(stp_4 + vec3<f32>(0.0f, _S108.y, 0.0f));
        var _S113 : f32 = _S112 - _S109;
        var _S114 : f32 = scalar_0(stp_4 + vec3<f32>(0.0f, 0.0f, _S108.z));
        var _S115 : vec4<f32> = sv_0(s_4, u32(1));
        c_4[i32(3)] = c_4.w * (_S115.x + _S115.y * power_0(length(vec3<f32>(_S111, _S113, _S114 - _S109)), _S115.z));
        return c_4;
    }
    var _S116 : bool;
    if(_S106 == u32(6))
    {
        _S116 = true;
    }
    else
    {
        _S116 = _S106 == u32(4);
    }
    if(_S116)
    {
        _S116 = true;
    }
    else
    {
        _S116 = _S106 == u32(10);
    }
    if(_S116)
    {
        return c_4;
    }
    var _S117 : f32 = sv_0(s_4, u32(6)).z;
    var _S118 : bool = ((sv_0(s_4, u32(7)).x) > 0.0f);
    var _S119 : bool = _S106 == u32(8);
    if(_S119)
    {
        _S116 = _S117 == 0.0f;
    }
    else
    {
        _S116 = false;
    }
    if(_S116)
    {
        if(_S118)
        {
            c_4 = vec4<f32>(sv_0(s_4, u32(8)).xyz, c_4.w * (1.0f - sv_0(s_4, u32(7)).w));
        }
        return c_4;
    }
    var _S120 : vec3<f32> = normalAt_0(s_4, stp_4);
    if((length(_S120)) == 0.0f)
    {
        return c_4;
    }
    var _S121 : f32 = dot(_S120, gView_0);
    var w_2 : f32;
    if(_S106 == u32(3))
    {
        if((_S121 < 0.0f))
        {
            c_4[i32(3)] = 0.0f;
            return c_4;
        }
        var _S122 : f32 = acos(min(1.0f, _S121));
        var _S123 : i32 = max(i32(1), i32(sv_0(s_4, u32(1)).w));
        var _S124 : vec4<f32> = sv_0(s_4, u32(2));
        var col_0 : vec4<f32>;
        if(_S123 != i32(1))
        {
            var _S125 : i32 = _S123 - i32(1);
            var _S126 : f32 = f32(_S123);
            var _S127 : i32 = min(_S125, i32(_S122 / 1.5707962512969971f * _S126));
            var _S128 : f32 = 1.0f - (f32(_S127) + 0.5f) / _S126;
            if(_S127 == i32(0))
            {
                w_2 = 1.0f;
            }
            else
            {
                if(_S127 == _S125)
                {
                    w_2 = 0.0f;
                }
                else
                {
                    w_2 = _S128;
                }
            }
            col_0 = cartoonMix_0(sv_0(s_4, u32(3)), sv_0(s_4, u32(2)), w_2);
        }
        else
        {
            col_0 = _S124;
        }
        return vec4<f32>(col_0.xyz, c_4.w * col_0.w);
    }
    if(_S106 == u32(5))
    {
        var _S129 : f32 = abs(_S121);
        if((_S129 >= (cos(sv_0(s_4, u32(5)).x))))
        {
            return c_4;
        }
        return vec4<f32>(c_4.xyz * vec3<f32>(_S129) + sv_0(s_4, u32(4)).xyz * vec3<f32>((1.0f - _S129)), c_4.w);
    }
    if(_S106 == u32(7))
    {
        c_4[i32(3)] = c_4.w * (sv_0(s_4, u32(6)).x + sv_0(s_4, u32(5)).w * power_0(1.0f - abs(_S121), sv_0(s_4, u32(6)).y));
        return c_4;
    }
    var k_4 : i32;
    var rgb_1 : vec3<f32>;
    if(_S106 == u32(9))
    {
        var _S130 : vec3<f32> = vec3<f32>(0.0f);
        k_4 = i32(0);
        rgb_1 = _S130;
        loop
        {
            if((k_4 < i32(V_0.ids_0.w)))
            {
            }
            else
            {
                break;
            }
            var _S131 : f32 = (1.0f + dot(toLight_0(k_4, p_1), _S120)) / 2.0f;
            var rgb_2 : vec3<f32> = rgb_1 + (vec3<f32>(_S131) * sv_0(s_4, u32(12)).xyz + vec3<f32>((1.0f - _S131)) * sv_0(s_4, u32(11)).xyz);
            k_4 = k_4 + i32(1);
            rgb_1 = rgb_2;
        }
        return vec4<f32>(clamp(rgb_1, _S130, vec3<f32>(1.0f)), c_4.w);
    }
    if(_S119)
    {
        var _S132 : f32 = select(1.0f, 1.0f - sv_0(s_4, u32(7)).w, _S118);
        var _S133 : vec3<f32> = select(c_4.xyz, sv_0(s_4, u32(8)).xyz, _S118);
        var _S134 : vec3<f32> = vec3<f32>(0.0f);
        var _S135 : vec3<f32> = select(_S134, sv_0(s_4, u32(9)).xyz, _S118);
        var _S136 : vec3<f32> = select(_S134, sv_0(s_4, u32(10)).xyz, _S118);
        var _S137 : f32 = select(0.0f, sv_0(s_4, u32(7)).y, _S118);
        var _S138 : f32 = select(0.0f, sv_0(s_4, u32(7)).z * 128.0f, _S118);
        var _S139 : vec3<f32> = (((mat4x4<f32>(V_0.world_0.data_0[i32(0)][i32(0)], V_0.world_0.data_0[i32(0)][i32(1)], V_0.world_0.data_0[i32(0)][i32(2)], V_0.world_0.data_0[i32(0)][i32(3)], V_0.world_0.data_0[i32(1)][i32(0)], V_0.world_0.data_0[i32(1)][i32(1)], V_0.world_0.data_0[i32(1)][i32(2)], V_0.world_0.data_0[i32(1)][i32(3)], V_0.world_0.data_0[i32(2)][i32(0)], V_0.world_0.data_0[i32(2)][i32(1)], V_0.world_0.data_0[i32(2)][i32(2)], V_0.world_0.data_0[i32(2)][i32(3)], V_0.world_0.data_0[i32(3)][i32(0)], V_0.world_0.data_0[i32(3)][i32(1)], V_0.world_0.data_0[i32(3)][i32(2)], V_0.world_0.data_0[i32(3)][i32(3)])) * (vec4<f32>(p_1, 1.0f)))).xyz;
        k_4 = i32(0);
        rgb_1 = _S136;
        loop
        {
            if((k_4 < i32(V_0.ids_0.w)))
            {
            }
            else
            {
                break;
            }
            var _S140 : i32 = k_4;
            var _S141 : f32 = falloff_0(k_4, _S139);
            if((_S141 <= 0.0f))
            {
                k_4 = k_4 + i32(1);
                continue;
            }
            var _S142 : vec3<f32> = toLight_0(k_4, p_1);
            var _S143 : f32 = max(0.0f, dot(_S120, _S142));
            var _S144 : f32 = select(0.0f, power_0(max(0.0f, dot(_S120, safeNormalize_0(_S142 + gView_0))), _S138), ((_S135.x + _S135.y + _S135.z) > 0.0f));
            if(((sv_0(s_4, u32(6)).w) > 0.0f))
            {
                var _S145 : f32 = shadowTransmittance_0(k_4, p_1);
                w_2 = _S145;
            }
            else
            {
                w_2 = 1.0f;
            }
            var _S146 : vec3<f32> = lights_0[_S140].color_0.xyz;
            rgb_1 = rgb_1 + (vec3<f32>(lights_0[_S140].a_0.z) * _S146 * _S133 * vec3<f32>(_S137) + vec3<f32>(lights_0[_S140].a_0.y) * _S146 * (_S133 * vec3<f32>(_S143) + _S135 * vec3<f32>(_S144)) * vec3<f32>(w_2)) * vec3<f32>(_S141);
            k_4 = k_4 + i32(1);
        }
        return vec4<f32>(clamp(fogged_0(rgb_1, _S139), _S134, vec3<f32>(1.0f)), c_4.w * _S132);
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
            var _S147 : vec4<f32> = samp_0(table_0, vec3<f32>(o1_0, o2_0, 0.5f), true);
            return _S147.x;
        }
        return o1_0;
    }
    return constant_0;
}

fn blended_0( s_5 : i32,  c_5 : vec4<f32>,  b_1 : vec4<f32>) -> vec4<f32>
{
    var _S148 : vec4<f32> = sv_0(s_5, u32(13));
    var _S149 : f32 = c_5.w;
    var _S150 : f32 = b_1.w;
    var _S151 : f32 = weight_0(_S148.x, sv_0(s_5, u32(9)).w, i32(_S148.z), _S149, _S150);
    var _S152 : f32 = weight_0(_S148.y, sv_0(s_5, u32(10)).w, i32(_S148.w), _S149, _S150);
    return clamp(c_5 * vec4<f32>(_S151) + b_1 * vec4<f32>(_S152), vec4<f32>(0.0f), vec4<f32>(1.0f));
}

fn runStyle_0( s_6 : i32,  p_2 : vec3<f32>,  stp_5 : vec3<f32>,  voxel_2 : vec4<f32>) -> vec4<f32>
{
    var _S153 : u32 = styles_0[s_6].first_0 + styles_0[s_6].count_0;
    var c_6 : vec4<f32> = voxel_2;
    var _S154 : vec4<f32> = vec4<f32>(0.0f);
    var savedC_0 : array<vec4<f32>, i32(17)>;
    savedC_0[i32(0)] = _S154;
    savedC_0[i32(1)] = _S154;
    savedC_0[i32(2)] = _S154;
    savedC_0[i32(3)] = _S154;
    savedC_0[i32(4)] = _S154;
    savedC_0[i32(5)] = _S154;
    savedC_0[i32(6)] = _S154;
    savedC_0[i32(7)] = _S154;
    savedC_0[i32(8)] = _S154;
    savedC_0[i32(9)] = _S154;
    savedC_0[i32(10)] = _S154;
    savedC_0[i32(11)] = _S154;
    savedC_0[i32(12)] = _S154;
    savedC_0[i32(13)] = _S154;
    savedC_0[i32(14)] = _S154;
    savedC_0[i32(15)] = _S154;
    savedC_0[i32(16)] = _S154;
    var savedV_0 : array<vec4<f32>, i32(17)>;
    savedV_0[i32(0)] = _S154;
    savedV_0[i32(1)] = _S154;
    savedV_0[i32(2)] = _S154;
    savedV_0[i32(3)] = _S154;
    savedV_0[i32(4)] = _S154;
    savedV_0[i32(5)] = _S154;
    savedV_0[i32(6)] = _S154;
    savedV_0[i32(7)] = _S154;
    savedV_0[i32(8)] = _S154;
    savedV_0[i32(9)] = _S154;
    savedV_0[i32(10)] = _S154;
    savedV_0[i32(11)] = _S154;
    savedV_0[i32(12)] = _S154;
    savedV_0[i32(13)] = _S154;
    savedV_0[i32(14)] = _S154;
    savedV_0[i32(15)] = _S154;
    savedV_0[i32(16)] = _S154;
    var vox_0 : vec4<f32> = voxel_2;
    var k_5 : u32 = styles_0[s_6].first_0;
    var depth_0 : i32 = i32(0);
    loop
    {
        if((k_5 < _S153))
        {
        }
        else
        {
            break;
        }
        var _S155 : vec4<i32> = ops_0[k_5];
        var _S156 : i32 = _S155.x;
        if(_S156 == i32(0))
        {
            var _S157 : vec4<f32> = applyLeaf_0(_S155.y, p_2, stp_5, vox_0, c_6);
            c_6 = _S157;
        }
        else
        {
            var vox_1 : vec4<f32>;
            var depth_1 : i32;
            if(_S156 == i32(1))
            {
                savedC_0[depth_0] = c_6;
                savedV_0[depth_0] = vox_0;
                var _S158 : i32 = depth_0 + i32(1);
                var vox_2 : vec4<f32> = samp_0(_S155.z, stp_5, true);
                c_6 = vox_2;
                var _S159 : i32 = _S155.w;
                if(_S159 == i32(0))
                {
                    c_6[i32(3)] = vox_2.x;
                }
                else
                {
                    if(_S159 == i32(2))
                    {
                        c_6 = _S154;
                    }
                }
                vox_1 = vox_2;
                depth_1 = _S158;
            }
            else
            {
                var depth_2 : i32 = depth_0 - i32(1);
                var _S160 : vec4<f32> = blended_0(_S155.y, savedC_0[depth_2], c_6);
                c_6 = _S160;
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
    var _S161 : f32 = acc_0.w;
    var _S162 : f32 = (1.0f - _S161) * clamp(alpha_0, 0.0f, 1.0f);
    return vec4<f32>(acc_0.xyz + vec3<f32>(_S162) * c_7.xyz, _S161 + _S162);
}

fn finish_0( acc_1 : vec4<f32>) -> vec4<f32>
{
    var _S163 : f32 = acc_1.w;
    if((_S163 <= 0.0f))
    {
        return vec4<f32>(0.0f);
    }
    return clamp(vec4<f32>(acc_1.xyz / vec3<f32>(_S163), _S163), vec4<f32>(0.0f), vec4<f32>(1.0f));
}

fn isoSurfaces_0( t0_3 : f32,  t1_3 : f32) -> vec4<f32>
{
    var acc_2 : vec4<f32>;
    var _S164 : i32 = i32(V_0.iso_0.y);
    if(_S164 == i32(0))
    {
        return vec4<f32>(0.0f);
    }
    var _S165 : vec4<f32> = vec4<f32>(0.0f);
    var _S166 : f32 = scalar_0(texCoord_0(at_0(t0_3)));
    var _S167 : vec2<f32> = march_0(t0_3, t1_3, gStep_0);
    var acc_3 : vec4<f32> = _S165;
    var prev_0 : f32 = _S166;
    var prevT_0 : f32 = t0_3;
    var i_7 : i32 = i32(1);
    loop
    {
        var _S168 : bool;
        if((i_7 <= (max(i32(1), i32(_S167.y)))))
        {
            _S168 = ((acc_3.w) < 0.99500000476837158f);
        }
        else
        {
            _S168 = false;
        }
        if(_S168)
        {
        }
        else
        {
            acc_2 = acc_3;
            break;
        }
        var _S169 : f32 = min(t0_3 + f32(i_7) * _S167.x, t1_3);
        var _S170 : f32 = scalar_0(texCoord_0(at_0(_S169)));
        acc_2 = acc_3;
        var k_6 : i32 = i32(0);
        loop
        {
            if((k_6 < _S164))
            {
            }
            else
            {
                break;
            }
            var _S171 : vec2<f32> = surfaces_0[select(_S164 - i32(1) - k_6, k_6, (_S170 >= prev_0))];
            var _S172 : f32 = _S171.x;
            var _S173 : bool;
            if((prev_0 < _S172))
            {
                _S173 = (_S170 >= _S172);
            }
            else
            {
                _S173 = false;
            }
            var _S174 : bool;
            if(_S173)
            {
                _S174 = true;
            }
            else
            {
                if((prev_0 > _S172))
                {
                    _S174 = (_S170 <= _S172);
                }
                else
                {
                    _S174 = false;
                }
            }
            if(!_S174)
            {
                k_6 = k_6 + i32(1);
                continue;
            }
            var _S175 : vec3<f32> = at_0(prevT_0 + (_S172 - prev_0) / (_S170 - prev_0) * (_S169 - prevT_0));
            var _S176 : vec3<f32> = texCoord_0(_S175);
            var _S177 : vec3<f32> = gradient_0(_S176);
            if(!((length(_S177)) > (V_0.iso_0.x)))
            {
                k_6 = k_6 + i32(1);
                continue;
            }
            var _S178 : vec4<f32> = samp_0(voxelsId_0(), _S176, true);
            var voxel_3 : vec4<f32> = _S178;
            voxel_3[i32(3)] = 1.0f;
            var _S179 : vec4<f32> = voxel_3;
            var _S180 : i32 = i32(_S171.y);
            var _S181 : bool = (_S180 >= i32(0));
            var _S182 : bool;
            if(_S181)
            {
                _S182 = (sv_0(_S180, u32(0)).y) == 0.0f;
            }
            else
            {
                _S182 = false;
            }
            if(_S182)
            {
                k_6 = k_6 + i32(1);
                continue;
            }
            var c_8 : vec4<f32>;
            if(_S181)
            {
                gDensity_0 = styles_0[_S180].density_0;
                var _S183 : vec4<f32> = runStyle_0(_S180, _S175, _S176, voxel_3);
                c_8 = _S183;
            }
            else
            {
                c_8 = _S179;
            }
            acc_2 = over_0(acc_2, c_8, c_8.w);
            k_6 = k_6 + i32(1);
        }
        if((_S169 >= t1_3))
        {
            break;
        }
        var _S184 : i32 = i_7 + i32(1);
        acc_3 = acc_2;
        prev_0 = _S170;
        prevT_0 = _S169;
        i_7 = _S184;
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
    var _S185 : Proj_0;
    _S185.best_0 = best_1;
    _S185.alpha_1 = alpha_2;
    _S185.sum_2 = sum_3;
    _S185.alphaSum_0 = alphaSum_1;
    _S185.count_1 = count_2;
    _S185.found_0 = found_1;
    _S185.settled_0 = settled_1;
    return _S185;
}

fn projectSample_0( s_7 : i32,  pr_0 : ptr<function, Proj_0>,  voxel_4 : vec4<f32>)
{
    var _S186 : f32 = (voxel_4.x + voxel_4.y + voxel_4.z) / 3.0f;
    var _S187 : VTex_std430_0 = textures_0[voxelsId_0()];
    var _S188 : bool;
    if((_S187.components_0) == u32(2))
    {
        _S188 = true;
    }
    else
    {
        _S188 = (_S187.components_0) == u32(4);
    }
    var _S189 : f32 = select(1.0f, voxel_4.w, _S188);
    (*pr_0).count_1 = (*pr_0).count_1 + 1.0f;
    (*pr_0).sum_2 = (*pr_0).sum_2 + _S186;
    (*pr_0).alphaSum_0 = (*pr_0).alphaSum_0 + _S189;
    if((*pr_0).settled_0)
    {
        return;
    }
    var _S190 : f32 = sv_0(s_7, u32(5)).y;
    if(_S190 == 3.0f)
    {
        return;
    }
    var _S191 : bool = _S190 == 1.0f;
    var _S192 : f32 = sv_0(s_7, u32(5)).z;
    if(!(*pr_0).found_0)
    {
        _S188 = true;
    }
    else
    {
        _S188 = select((_S186 < ((*pr_0).best_0)), (_S186 > ((*pr_0).best_0)), _S191);
    }
    if((_S192 > 0.0f))
    {
        var _S193 : bool = select((((*pr_0).best_0) < _S192), (((*pr_0).best_0) > _S192), _S191);
        var _S194 : bool = select((_S186 > ((*pr_0).best_0 + 9.9999997473787516e-05f)), (_S186 < ((*pr_0).best_0 - 9.9999997473787516e-05f)), _S191);
        var _S195 : bool;
        if((*pr_0).found_0)
        {
            _S195 = _S193;
        }
        else
        {
            _S195 = false;
        }
        if(_S195)
        {
            _S195 = _S194;
        }
        else
        {
            _S195 = false;
        }
        if(_S195)
        {
            (*pr_0).settled_0 = true;
            return;
        }
    }
    if(_S188)
    {
        (*pr_0).best_0 = _S186;
        (*pr_0).alpha_1 = _S189;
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
        var _S196 : f32 = pr_1.sum_2 / pr_1.count_1;
        return vec4<f32>(_S196, _S196, _S196, pr_1.alphaSum_0 / pr_1.count_1);
    }
    return vec4<f32>(pr_1.best_0, pr_1.best_0, pr_1.best_0, pr_1.alpha_1);
}

fn project_0( s_9 : i32,  t0_4 : f32,  t1_4 : f32) -> vec4<f32>
{
    var pr_2 : Proj_0 = Proj_x24init_0(0.0f, 0.0f, 0.0f, 0.0f, 0.0f, false, false);
    pr_2.alpha_1 = 1.0f;
    var _S197 : vec2<f32> = march_0(t0_4, t1_4, gStep_0);
    var i_8 : i32 = i32(0);
    loop
    {
        var _S198 : bool;
        if((i_8 < i32(_S197.y)))
        {
            _S198 = ((t0_4 + (f32(i_8) + 0.5f) * _S197.x) < t1_4);
        }
        else
        {
            _S198 = false;
        }
        if(_S198)
        {
        }
        else
        {
            break;
        }
        var _S199 : vec4<f32> = samp_0(voxelsId_0(), texCoord_0(at_0(t0_4 + (f32(i_8) + 0.5f) * _S197.x)), true);
        projectSample_0(s_9, &(pr_2), _S199);
        i_8 = i_8 + i32(1);
    }
    return clamp(projectResult_0(s_9, pr_2), vec4<f32>(0.0f), vec4<f32>(1.0f));
}

fn segmentAt_0( stp_6 : vec3<f32>) -> i32
{
    var _S200 : i32 = i32(V_0.ids_0.z);
    if(!texOk_0(_S200))
    {
        return i32(0);
    }
    if((any(((textures_0[_S200].dims_1) != (textures_0[voxelsId_0()].dims_1)))))
    {
        return i32(0);
    }
    var _S201 : vec4<f32> = samp_0(_S200, stp_6, false);
    return i32(round(_S201.x * 255.0f));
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
    var _S202 : vec4<f32> = runStyle_0(s_10, p_3, stp_7, voxel_5);
    return _S202;
}

fn composite_0( t0_5 : f32,  t1_5 : f32) -> vec4<f32>
{
    var style_0 : i32;
    var _S203 : vec4<f32> = vec4<f32>(0.0f);
    var _S204 : Proj_0 = Proj_0( 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, false, false );
    var projected_0 : array<Proj_0, i32(256)>;
    projected_0[i32(0)] = _S204;
    projected_0[i32(1)] = _S204;
    projected_0[i32(2)] = _S204;
    projected_0[i32(3)] = _S204;
    projected_0[i32(4)] = _S204;
    projected_0[i32(5)] = _S204;
    projected_0[i32(6)] = _S204;
    projected_0[i32(7)] = _S204;
    projected_0[i32(8)] = _S204;
    projected_0[i32(9)] = _S204;
    projected_0[i32(10)] = _S204;
    projected_0[i32(11)] = _S204;
    projected_0[i32(12)] = _S204;
    projected_0[i32(13)] = _S204;
    projected_0[i32(14)] = _S204;
    projected_0[i32(15)] = _S204;
    projected_0[i32(16)] = _S204;
    projected_0[i32(17)] = _S204;
    projected_0[i32(18)] = _S204;
    projected_0[i32(19)] = _S204;
    projected_0[i32(20)] = _S204;
    projected_0[i32(21)] = _S204;
    projected_0[i32(22)] = _S204;
    projected_0[i32(23)] = _S204;
    projected_0[i32(24)] = _S204;
    projected_0[i32(25)] = _S204;
    projected_0[i32(26)] = _S204;
    projected_0[i32(27)] = _S204;
    projected_0[i32(28)] = _S204;
    projected_0[i32(29)] = _S204;
    projected_0[i32(30)] = _S204;
    projected_0[i32(31)] = _S204;
    projected_0[i32(32)] = _S204;
    projected_0[i32(33)] = _S204;
    projected_0[i32(34)] = _S204;
    projected_0[i32(35)] = _S204;
    projected_0[i32(36)] = _S204;
    projected_0[i32(37)] = _S204;
    projected_0[i32(38)] = _S204;
    projected_0[i32(39)] = _S204;
    projected_0[i32(40)] = _S204;
    projected_0[i32(41)] = _S204;
    projected_0[i32(42)] = _S204;
    projected_0[i32(43)] = _S204;
    projected_0[i32(44)] = _S204;
    projected_0[i32(45)] = _S204;
    projected_0[i32(46)] = _S204;
    projected_0[i32(47)] = _S204;
    projected_0[i32(48)] = _S204;
    projected_0[i32(49)] = _S204;
    projected_0[i32(50)] = _S204;
    projected_0[i32(51)] = _S204;
    projected_0[i32(52)] = _S204;
    projected_0[i32(53)] = _S204;
    projected_0[i32(54)] = _S204;
    projected_0[i32(55)] = _S204;
    projected_0[i32(56)] = _S204;
    projected_0[i32(57)] = _S204;
    projected_0[i32(58)] = _S204;
    projected_0[i32(59)] = _S204;
    projected_0[i32(60)] = _S204;
    projected_0[i32(61)] = _S204;
    projected_0[i32(62)] = _S204;
    projected_0[i32(63)] = _S204;
    projected_0[i32(64)] = _S204;
    projected_0[i32(65)] = _S204;
    projected_0[i32(66)] = _S204;
    projected_0[i32(67)] = _S204;
    projected_0[i32(68)] = _S204;
    projected_0[i32(69)] = _S204;
    projected_0[i32(70)] = _S204;
    projected_0[i32(71)] = _S204;
    projected_0[i32(72)] = _S204;
    projected_0[i32(73)] = _S204;
    projected_0[i32(74)] = _S204;
    projected_0[i32(75)] = _S204;
    projected_0[i32(76)] = _S204;
    projected_0[i32(77)] = _S204;
    projected_0[i32(78)] = _S204;
    projected_0[i32(79)] = _S204;
    projected_0[i32(80)] = _S204;
    projected_0[i32(81)] = _S204;
    projected_0[i32(82)] = _S204;
    projected_0[i32(83)] = _S204;
    projected_0[i32(84)] = _S204;
    projected_0[i32(85)] = _S204;
    projected_0[i32(86)] = _S204;
    projected_0[i32(87)] = _S204;
    projected_0[i32(88)] = _S204;
    projected_0[i32(89)] = _S204;
    projected_0[i32(90)] = _S204;
    projected_0[i32(91)] = _S204;
    projected_0[i32(92)] = _S204;
    projected_0[i32(93)] = _S204;
    projected_0[i32(94)] = _S204;
    projected_0[i32(95)] = _S204;
    projected_0[i32(96)] = _S204;
    projected_0[i32(97)] = _S204;
    projected_0[i32(98)] = _S204;
    projected_0[i32(99)] = _S204;
    projected_0[i32(100)] = _S204;
    projected_0[i32(101)] = _S204;
    projected_0[i32(102)] = _S204;
    projected_0[i32(103)] = _S204;
    projected_0[i32(104)] = _S204;
    projected_0[i32(105)] = _S204;
    projected_0[i32(106)] = _S204;
    projected_0[i32(107)] = _S204;
    projected_0[i32(108)] = _S204;
    projected_0[i32(109)] = _S204;
    projected_0[i32(110)] = _S204;
    projected_0[i32(111)] = _S204;
    projected_0[i32(112)] = _S204;
    projected_0[i32(113)] = _S204;
    projected_0[i32(114)] = _S204;
    projected_0[i32(115)] = _S204;
    projected_0[i32(116)] = _S204;
    projected_0[i32(117)] = _S204;
    projected_0[i32(118)] = _S204;
    projected_0[i32(119)] = _S204;
    projected_0[i32(120)] = _S204;
    projected_0[i32(121)] = _S204;
    projected_0[i32(122)] = _S204;
    projected_0[i32(123)] = _S204;
    projected_0[i32(124)] = _S204;
    projected_0[i32(125)] = _S204;
    projected_0[i32(126)] = _S204;
    projected_0[i32(127)] = _S204;
    projected_0[i32(128)] = _S204;
    projected_0[i32(129)] = _S204;
    projected_0[i32(130)] = _S204;
    projected_0[i32(131)] = _S204;
    projected_0[i32(132)] = _S204;
    projected_0[i32(133)] = _S204;
    projected_0[i32(134)] = _S204;
    projected_0[i32(135)] = _S204;
    projected_0[i32(136)] = _S204;
    projected_0[i32(137)] = _S204;
    projected_0[i32(138)] = _S204;
    projected_0[i32(139)] = _S204;
    projected_0[i32(140)] = _S204;
    projected_0[i32(141)] = _S204;
    projected_0[i32(142)] = _S204;
    projected_0[i32(143)] = _S204;
    projected_0[i32(144)] = _S204;
    projected_0[i32(145)] = _S204;
    projected_0[i32(146)] = _S204;
    projected_0[i32(147)] = _S204;
    projected_0[i32(148)] = _S204;
    projected_0[i32(149)] = _S204;
    projected_0[i32(150)] = _S204;
    projected_0[i32(151)] = _S204;
    projected_0[i32(152)] = _S204;
    projected_0[i32(153)] = _S204;
    projected_0[i32(154)] = _S204;
    projected_0[i32(155)] = _S204;
    projected_0[i32(156)] = _S204;
    projected_0[i32(157)] = _S204;
    projected_0[i32(158)] = _S204;
    projected_0[i32(159)] = _S204;
    projected_0[i32(160)] = _S204;
    projected_0[i32(161)] = _S204;
    projected_0[i32(162)] = _S204;
    projected_0[i32(163)] = _S204;
    projected_0[i32(164)] = _S204;
    projected_0[i32(165)] = _S204;
    projected_0[i32(166)] = _S204;
    projected_0[i32(167)] = _S204;
    projected_0[i32(168)] = _S204;
    projected_0[i32(169)] = _S204;
    projected_0[i32(170)] = _S204;
    projected_0[i32(171)] = _S204;
    projected_0[i32(172)] = _S204;
    projected_0[i32(173)] = _S204;
    projected_0[i32(174)] = _S204;
    projected_0[i32(175)] = _S204;
    projected_0[i32(176)] = _S204;
    projected_0[i32(177)] = _S204;
    projected_0[i32(178)] = _S204;
    projected_0[i32(179)] = _S204;
    projected_0[i32(180)] = _S204;
    projected_0[i32(181)] = _S204;
    projected_0[i32(182)] = _S204;
    projected_0[i32(183)] = _S204;
    projected_0[i32(184)] = _S204;
    projected_0[i32(185)] = _S204;
    projected_0[i32(186)] = _S204;
    projected_0[i32(187)] = _S204;
    projected_0[i32(188)] = _S204;
    projected_0[i32(189)] = _S204;
    projected_0[i32(190)] = _S204;
    projected_0[i32(191)] = _S204;
    projected_0[i32(192)] = _S204;
    projected_0[i32(193)] = _S204;
    projected_0[i32(194)] = _S204;
    projected_0[i32(195)] = _S204;
    projected_0[i32(196)] = _S204;
    projected_0[i32(197)] = _S204;
    projected_0[i32(198)] = _S204;
    projected_0[i32(199)] = _S204;
    projected_0[i32(200)] = _S204;
    projected_0[i32(201)] = _S204;
    projected_0[i32(202)] = _S204;
    projected_0[i32(203)] = _S204;
    projected_0[i32(204)] = _S204;
    projected_0[i32(205)] = _S204;
    projected_0[i32(206)] = _S204;
    projected_0[i32(207)] = _S204;
    projected_0[i32(208)] = _S204;
    projected_0[i32(209)] = _S204;
    projected_0[i32(210)] = _S204;
    projected_0[i32(211)] = _S204;
    projected_0[i32(212)] = _S204;
    projected_0[i32(213)] = _S204;
    projected_0[i32(214)] = _S204;
    projected_0[i32(215)] = _S204;
    projected_0[i32(216)] = _S204;
    projected_0[i32(217)] = _S204;
    projected_0[i32(218)] = _S204;
    projected_0[i32(219)] = _S204;
    projected_0[i32(220)] = _S204;
    projected_0[i32(221)] = _S204;
    projected_0[i32(222)] = _S204;
    projected_0[i32(223)] = _S204;
    projected_0[i32(224)] = _S204;
    projected_0[i32(225)] = _S204;
    projected_0[i32(226)] = _S204;
    projected_0[i32(227)] = _S204;
    projected_0[i32(228)] = _S204;
    projected_0[i32(229)] = _S204;
    projected_0[i32(230)] = _S204;
    projected_0[i32(231)] = _S204;
    projected_0[i32(232)] = _S204;
    projected_0[i32(233)] = _S204;
    projected_0[i32(234)] = _S204;
    projected_0[i32(235)] = _S204;
    projected_0[i32(236)] = _S204;
    projected_0[i32(237)] = _S204;
    projected_0[i32(238)] = _S204;
    projected_0[i32(239)] = _S204;
    projected_0[i32(240)] = _S204;
    projected_0[i32(241)] = _S204;
    projected_0[i32(242)] = _S204;
    projected_0[i32(243)] = _S204;
    projected_0[i32(244)] = _S204;
    projected_0[i32(245)] = _S204;
    projected_0[i32(246)] = _S204;
    projected_0[i32(247)] = _S204;
    projected_0[i32(248)] = _S204;
    projected_0[i32(249)] = _S204;
    projected_0[i32(250)] = _S204;
    projected_0[i32(251)] = _S204;
    projected_0[i32(252)] = _S204;
    projected_0[i32(253)] = _S204;
    projected_0[i32(254)] = _S204;
    projected_0[i32(255)] = _S204;
    var _S205 : bool = (V_0.dims_0.w) == 3.0f;
    var _S206 : vec2<f32> = march_0(t0_5, t1_5, gStep_0);
    var acc_4 : vec4<f32> = _S203;
    var lastProjected_0 : i32 = i32(-1);
    var i_9 : i32 = i32(0);
    loop
    {
        var _S207 : bool;
        if((i_9 < i32(_S206.y)))
        {
            _S207 = ((t0_5 + (f32(i_9) + 0.5f) * _S206.x) < t1_5);
        }
        else
        {
            _S207 = false;
        }
        var _S208 : bool;
        if(_S207)
        {
            _S208 = ((acc_4.w) < 0.99500000476837158f);
        }
        else
        {
            _S208 = false;
        }
        if(_S208)
        {
        }
        else
        {
            break;
        }
        var _S209 : f32 = _S206.x;
        var _S210 : vec3<f32> = at_0(t0_5 + (f32(i_9) + 0.5f) * _S209);
        var _S211 : vec3<f32> = texCoord_0(_S210);
        var _S212 : vec4<f32> = samp_0(voxelsId_0(), _S211, true);
        var _S213 : i32 = select(i32(-1), i32(0), ((V_0.iso_0.z) > 0.0f));
        if(_S205)
        {
            var _S214 : i32 = segmentAt_0(_S211);
            if(!segmentOn_0(_S214))
            {
                i_9 = i_9 + i32(1);
                continue;
            }
            var _S215 : bool;
            if((_S214 >= i32(0)))
            {
                _S215 = (f32(_S214) < (V_0.iso_0.z));
            }
            else
            {
                _S215 = false;
            }
            var style_1 : i32 = select(i32(-1), _S214, _S215);
            var _S216 : bool;
            if((style_1 >= i32(0)))
            {
                _S216 = u32(sv_0(style_1, u32(0)).x) == u32(6);
            }
            else
            {
                _S216 = false;
            }
            var _S217 : bool;
            if(_S216)
            {
                _S217 = ((sv_0(style_1, u32(0)).y) > 0.0f);
            }
            else
            {
                _S217 = false;
            }
            if(_S217)
            {
                var _S218 : Proj_0 = projected_0[_S214];
                projectSample_0(style_1, &(_S218), _S212);
                projected_0[_S214] = _S218;
                lastProjected_0 = max(lastProjected_0, _S214);
                i_9 = i_9 + i32(1);
                continue;
            }
            style_0 = style_1;
        }
        else
        {
            style_0 = _S213;
        }
        gDensity_0 = i32(-1);
        if((style_0 >= i32(0)))
        {
            gDensity_0 = styles_0[style_0].density_0;
        }
        var _S219 : vec4<f32> = applyStyle_0(style_0, _S210, _S211, _S212);
        acc_4 = over_0(acc_4, _S219, 1.0f - pow(1.0f - clamp(_S219.w, 0.0f, 1.0f), _S209 / gRefStep_0));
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
        var _S220 : i32 = style_0;
        if(((projected_0[_S220].count_1) > 0.0f))
        {
            var _S221 : vec4<f32> = projectResult_0(style_0, projected_0[_S220]);
            acc_4 = over_0(acc_4, _S221, _S221.w);
        }
        style_0 = style_0 + i32(1);
    }
    return finish_0(acc_4);
}

fn shade_0( pos_0 : vec2<f32>) -> vec4<f32>
{
    var _S222 : f32 = (pos_0.x - V_0.region_0.x) / V_0.region_0.z * 2.0f - 1.0f;
    var _S223 : f32 = V_0.region_0.w;
    var _S224 : f32 = (V_0.region_0.y + _S223 - pos_0.y) / _S223 * 2.0f - 1.0f;
    var _S225 : f32 = storedDepth_0(vec2<i32>(pos_0), i32(0));
    if((_S225 >= 1.0f))
    {
        discard;
    }
    var _S226 : vec4<f32> = (((mat4x4<f32>(V_0.invVP_0.data_0[i32(0)][i32(0)], V_0.invVP_0.data_0[i32(0)][i32(1)], V_0.invVP_0.data_0[i32(0)][i32(2)], V_0.invVP_0.data_0[i32(0)][i32(3)], V_0.invVP_0.data_0[i32(1)][i32(0)], V_0.invVP_0.data_0[i32(1)][i32(1)], V_0.invVP_0.data_0[i32(1)][i32(2)], V_0.invVP_0.data_0[i32(1)][i32(3)], V_0.invVP_0.data_0[i32(2)][i32(0)], V_0.invVP_0.data_0[i32(2)][i32(1)], V_0.invVP_0.data_0[i32(2)][i32(2)], V_0.invVP_0.data_0[i32(2)][i32(3)], V_0.invVP_0.data_0[i32(3)][i32(0)], V_0.invVP_0.data_0[i32(3)][i32(1)], V_0.invVP_0.data_0[i32(3)][i32(2)], V_0.invVP_0.data_0[i32(3)][i32(3)])) * (vec4<f32>(_S222, _S224, 1.0f, 1.0f))));
    var _S227 : vec4<f32> = (((mat4x4<f32>(V_0.invVP_0.data_0[i32(0)][i32(0)], V_0.invVP_0.data_0[i32(0)][i32(1)], V_0.invVP_0.data_0[i32(0)][i32(2)], V_0.invVP_0.data_0[i32(0)][i32(3)], V_0.invVP_0.data_0[i32(1)][i32(0)], V_0.invVP_0.data_0[i32(1)][i32(1)], V_0.invVP_0.data_0[i32(1)][i32(2)], V_0.invVP_0.data_0[i32(1)][i32(3)], V_0.invVP_0.data_0[i32(2)][i32(0)], V_0.invVP_0.data_0[i32(2)][i32(1)], V_0.invVP_0.data_0[i32(2)][i32(2)], V_0.invVP_0.data_0[i32(2)][i32(3)], V_0.invVP_0.data_0[i32(3)][i32(0)], V_0.invVP_0.data_0[i32(3)][i32(1)], V_0.invVP_0.data_0[i32(3)][i32(2)], V_0.invVP_0.data_0[i32(3)][i32(3)])) * (vec4<f32>(_S222, _S224, _S225, 1.0f))));
    var _S228 : vec3<f32> = (((mat4x4<f32>(V_0.invWorld_0.data_0[i32(0)][i32(0)], V_0.invWorld_0.data_0[i32(0)][i32(1)], V_0.invWorld_0.data_0[i32(0)][i32(2)], V_0.invWorld_0.data_0[i32(0)][i32(3)], V_0.invWorld_0.data_0[i32(1)][i32(0)], V_0.invWorld_0.data_0[i32(1)][i32(1)], V_0.invWorld_0.data_0[i32(1)][i32(2)], V_0.invWorld_0.data_0[i32(1)][i32(3)], V_0.invWorld_0.data_0[i32(2)][i32(0)], V_0.invWorld_0.data_0[i32(2)][i32(1)], V_0.invWorld_0.data_0[i32(2)][i32(2)], V_0.invWorld_0.data_0[i32(2)][i32(3)], V_0.invWorld_0.data_0[i32(3)][i32(0)], V_0.invWorld_0.data_0[i32(3)][i32(1)], V_0.invWorld_0.data_0[i32(3)][i32(2)], V_0.invWorld_0.data_0[i32(3)][i32(3)])) * (vec4<f32>(_S226.xyz / vec3<f32>(_S226.w), 1.0f)))).xyz;
    var _S229 : vec3<f32> = (((mat4x4<f32>(V_0.invWorld_0.data_0[i32(0)][i32(0)], V_0.invWorld_0.data_0[i32(0)][i32(1)], V_0.invWorld_0.data_0[i32(0)][i32(2)], V_0.invWorld_0.data_0[i32(0)][i32(3)], V_0.invWorld_0.data_0[i32(1)][i32(0)], V_0.invWorld_0.data_0[i32(1)][i32(1)], V_0.invWorld_0.data_0[i32(1)][i32(2)], V_0.invWorld_0.data_0[i32(1)][i32(3)], V_0.invWorld_0.data_0[i32(2)][i32(0)], V_0.invWorld_0.data_0[i32(2)][i32(1)], V_0.invWorld_0.data_0[i32(2)][i32(2)], V_0.invWorld_0.data_0[i32(2)][i32(3)], V_0.invWorld_0.data_0[i32(3)][i32(0)], V_0.invWorld_0.data_0[i32(3)][i32(1)], V_0.invWorld_0.data_0[i32(3)][i32(2)], V_0.invWorld_0.data_0[i32(3)][i32(3)])) * (_S227))).xyz;
    var _S230 : f32 = _S227.w;
    var _S231 : bool = _S230 != 0.0f;
    var direction_0 : vec3<f32>;
    if(_S231)
    {
        direction_0 = (((mat4x4<f32>(V_0.invWorld_0.data_0[i32(0)][i32(0)], V_0.invWorld_0.data_0[i32(0)][i32(1)], V_0.invWorld_0.data_0[i32(0)][i32(2)], V_0.invWorld_0.data_0[i32(0)][i32(3)], V_0.invWorld_0.data_0[i32(1)][i32(0)], V_0.invWorld_0.data_0[i32(1)][i32(1)], V_0.invWorld_0.data_0[i32(1)][i32(2)], V_0.invWorld_0.data_0[i32(1)][i32(3)], V_0.invWorld_0.data_0[i32(2)][i32(0)], V_0.invWorld_0.data_0[i32(2)][i32(1)], V_0.invWorld_0.data_0[i32(2)][i32(2)], V_0.invWorld_0.data_0[i32(2)][i32(3)], V_0.invWorld_0.data_0[i32(3)][i32(0)], V_0.invWorld_0.data_0[i32(3)][i32(1)], V_0.invWorld_0.data_0[i32(3)][i32(2)], V_0.invWorld_0.data_0[i32(3)][i32(3)])) * (vec4<f32>(_S227.xyz / vec3<f32>(_S230), 1.0f)))).xyz - _S228;
    }
    else
    {
        direction_0 = _S229;
    }
    var _S232 : vec3<f32> = V_0.dims_0.xyz / vec3<f32>(textures_0[voxelsId_0()].dims_1);
    gSpacing_0 = _S232;
    var _S233 : f32 = max(9.99999997475242708e-07f, min(abs(_S232.x), min(abs(_S232.y), abs(_S232.z))));
    gRefStep_0 = _S233;
    gStep_0 = _S233;
    var _S234 : vec3<f32> = safeNormalize_0(direction_0);
    gDir_0 = _S234;
    gOrigin_0 = _S228;
    gDensity_0 = i32(-1);
    var t0_6 : f32 = 0.0f;
    var t1_6 : f32 = 0.0f;
    var _S235 : bool = rayBox_0(_S228, _S234, &(t0_6), &(t1_6));
    if(!_S235)
    {
        discard;
    }
    t0_6 = max(t0_6, 0.0f);
    if(_S231)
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
        var _S236 : vec4<f32> = isoSurfaces_0(t0_6, t1_6);
        c_9 = _S236;
    }
    else
    {
        var _S237 : bool;
        if((V_0.dims_0.w) == 1.0f)
        {
            _S237 = u32(sv_0(i32(0), u32(0)).x) == u32(6);
        }
        else
        {
            _S237 = false;
        }
        if(_S237)
        {
            _S237 = ((sv_0(i32(0), u32(0)).y) > 0.0f);
        }
        else
        {
            _S237 = false;
        }
        if(_S237)
        {
            var _S238 : vec4<f32> = project_0(i32(0), t0_6, t1_6);
            c_9 = _S238;
        }
        else
        {
            var _S239 : vec4<f32> = composite_0(t0_6, t1_6);
            c_9 = _S239;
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
fn fs(@builtin(position) pos_1 : vec4<f32>) -> pixelOutput_0
{
    var _S240 : vec2<f32> = floor(pos_1.xy);
    var _S241 : vec4<f32> = stored_0(vec2<i32>(_S240), i32(0));
    var _S242 : vec4<f32> = shade_0(_S240 + vec2<f32>(0.5f));
    var _S243 : vec3<f32> = _S241.xyz;
    var _S244 : f32 = _S242.w;
    var _S245 : f32 = _S241.w;
    var _S246 : pixelOutput_0 = pixelOutput_0( vec4<f32>(_S243 + (_S242.xyz - _S243) * vec3<f32>(_S244), _S245 + _S244 * (1.0f - _S245)) );
    return _S246;
}

