struct _MatrixStorage_float4x4std140_0
{
    @align(16) data_0 : array<vec4<f32>, i32(4)>,
};

struct Bg_std140_0
{
    @align(16) eyeToBg_0 : _MatrixStorage_float4x4std140_0,
    @align(16) projX_0 : f32,
    @align(4) projY_0 : f32,
    @align(8) ortho_0 : u32,
    @align(4) opacity_0 : f32,
    @align(16) nSky_0 : u32,
    @align(4) nSkyAng_0 : u32,
    @align(8) nGround_0 : u32,
    @align(4) nGroundAng_0 : u32,
    @align(16) sky_0 : array<vec4<f32>, i32(16)>,
    @align(16) ground_0 : array<vec4<f32>, i32(16)>,
    @align(16) faces_0 : array<vec4<f32>, i32(6)>,
    @align(16) faceWrap_0 : array<vec4<u32>, i32(6)>,
    @align(16) capture_0 : u32,
    @align(4) opaquePanorama_0 : u32,
    @align(8) offset_0 : vec2<f32>,
};

@binding(0) @group(0) var<uniform> B_0 : Bg_std140_0;
@binding(1) @group(0) var atlas_0 : texture_2d<f32>;

fn fullscreen_0( i_0 : u32) -> vec4<f32>
{
    return vec4<f32>(vec2<f32>(f32((((i_0 << (u32(1)))) & (u32(2)))), f32((i_0 & (u32(2))))) * vec2<f32>(2.0f) - vec2<f32>(1.0f), 0.0f, 1.0f);
}

struct VOut_0
{
    @builtin(position) pos_0 : vec4<f32>,
    @location(0) ndc_0 : vec2<f32>,
};

fn VOut_x24init_0( pos_1 : vec4<f32>,  ndc_1 : vec2<f32>) -> VOut_0
{
    var _S1 : VOut_0;
    _S1.pos_0 = pos_1;
    _S1.ndc_0 = ndc_1;
    return _S1;
}

@vertex
fn vs(@builtin(vertex_index) i_1 : u32) -> VOut_0
{
    var _S2 : vec4<f32> = fullscreen_0(i_1);
    return VOut_x24init_0(_S2, _S2.xy);
}

fn ramp_0( ang_0 : f32,  ground_1 : bool) -> vec3<f32>
{
    var _S3 : u32 = select(B_0.nSky_0, B_0.nGround_0, ground_1);
    var _S4 : u32 = select(B_0.nSkyAng_0, B_0.nGroundAng_0, ground_1);
    var _S5 : array<vec4<f32>, i32(16)> = B_0.sky_0;
    var c_0 : array<vec4<f32>, i32(16)>;
    if(ground_1)
    {
        c_0 = B_0.ground_0;
    }
    else
    {
        c_0 = _S5;
    }
    var _S6 : bool;
    if((_S3 <= u32(1)))
    {
        _S6 = true;
    }
    else
    {
        _S6 = _S4 == u32(0);
    }
    if(_S6)
    {
        return c_0[i32(0)].xyz;
    }
    var _S7 : array<vec4<f32>, i32(16)> = c_0;
    var _S8 : f32 = c_0[i32(1)].w;
    if((ang_0 <= _S8))
    {
        return mix(c_0[i32(0)].xyz, _S7[i32(1)].xyz, vec3<f32>(select(0.0f, ang_0 / _S8, (_S8 > 9.99999997475242708e-07f))));
    }
    var i_2 : u32 = u32(1);
    loop
    {
        if((i_2 < _S4))
        {
            _S6 = ((i_2 + u32(1)) < _S3);
        }
        else
        {
            _S6 = false;
        }
        if(_S6)
        {
        }
        else
        {
            break;
        }
        var _S9 : u32 = i_2 + u32(1);
        var _S10 : array<vec4<f32>, i32(16)> = c_0;
        var _S11 : f32 = c_0[_S9].w;
        if((ang_0 <= _S11))
        {
            var _S12 : f32 = c_0[i_2].w;
            var _S13 : f32 = _S11 - _S12;
            var _S14 : vec3<f32> = c_0[i_2].xyz;
            return _S14 + (_S10[_S9].xyz - _S14) * vec3<f32>(select(0.0f, (ang_0 - _S12) / _S13, (_S13 > 9.99999997475242708e-07f)));
        }
        i_2 = _S9;
    }
    return c_0[_S3 - u32(1)].xyz;
}

struct CubeLookup_0
{
     uv_0 : vec2<f32>,
     face_0 : u32,
};

fn CubeLookup_x24init_0( uv_1 : vec2<f32>,  face_1 : u32) -> CubeLookup_0
{
    var _S15 : CubeLookup_0;
    _S15.uv_0 = uv_1;
    _S15.face_0 = face_1;
    return _S15;
}

fn cubeFaceUv_0( dir_0 : vec3<f32>) -> CubeLookup_0
{
    var _S16 : vec3<f32> = abs(dir_0);
    var _S17 : f32 = _S16.z;
    var _S18 : f32 = _S16.x;
    var _S19 : bool;
    if((_S17 >= _S18))
    {
        _S19 = (_S17 >= (_S16.y));
    }
    else
    {
        _S19 = false;
    }
    var uv_2 : vec2<f32>;
    var face_2 : u32;
    if(_S19)
    {
        var _S20 : f32 = dir_0.x / _S17;
        var _S21 : f32 = dir_0.y / _S17;
        if(((dir_0.z) < 0.0f))
        {
            uv_2 = vec2<f32>(_S20, _S21);
            face_2 = u32(0);
        }
        else
        {
            uv_2 = vec2<f32>(- _S20, _S21);
            face_2 = u32(1);
        }
    }
    else
    {
        var _S22 : f32 = _S16.y;
        if((_S18 >= _S22))
        {
            var _S23 : f32 = - dir_0.z / _S18;
            var _S24 : f32 = dir_0.y / _S18;
            if(((dir_0.x) > 0.0f))
            {
                uv_2 = vec2<f32>(- _S23, _S24);
                face_2 = u32(2);
            }
            else
            {
                uv_2 = vec2<f32>(_S23, _S24);
                face_2 = u32(3);
            }
        }
        else
        {
            var _S25 : f32 = dir_0.x / _S22;
            var _S26 : f32 = - dir_0.z / _S22;
            if(((dir_0.y) > 0.0f))
            {
                uv_2 = vec2<f32>(_S25, - _S26);
                face_2 = u32(4);
            }
            else
            {
                uv_2 = vec2<f32>(_S25, _S26);
                face_2 = u32(5);
            }
        }
    }
    var _S27 : vec2<f32> = vec2<f32>(0.5f);
    return CubeLookup_x24init_0(uv_2 * _S27 + _S27, face_2);
}

fn wrapf_0( c_1 : f32,  m_0 : u32,  n_0 : f32) -> f32
{
    if(m_0 == u32(1))
    {
        return c_1 - floor(c_1);
    }
    var _S28 : f32 = 0.5f / n_0;
    return clamp(c_1, _S28, 1.0f - _S28);
}

fn wrapIndex_0( x_0 : i32,  n_1 : i32,  m_1 : u32) -> i32
{
    if(m_1 == u32(1))
    {
        var _S29 : i32 = x_0 % n_1;
        var _S30 : i32 = (_S29 + n_1) % n_1;
        return _S30;
    }
    return clamp(x_0, i32(0), n_1 - i32(1));
}

fn faceTexel_0( f_0 : u32,  x_1 : i32,  y_0 : i32) -> vec4<f32>
{
    var _S31 : vec4<f32> = B_0.faces_0[f_0];
    var _S32 : vec4<u32> = B_0.faceWrap_0[f_0];
    var _S33 : i32 = wrapIndex_0(x_1, i32(B_0.faces_0[f_0].y), B_0.faceWrap_0[f_0].x);
    var _S34 : i32 = wrapIndex_0(y_0, i32(_S31.z), _S32.y);
    var _S35 : vec3<i32> = vec3<i32>(vec2<i32>(_S33, _S34 + i32(_S31.x)), i32(0));
    return (textureLoad((atlas_0), ((_S35)).xy, ((_S35)).z));
}

struct pixelOutput_0
{
    @location(0) output_0 : vec4<f32>,
};

struct pixelInput_0
{
    @location(0) ndc_2 : vec2<f32>,
};

@fragment
fn fs( _S36 : pixelInput_0, @builtin(position) pos_2 : vec4<f32>) -> pixelOutput_0
{
    var _S37 : vec3<f32> = normalize((((mat4x4<f32>(B_0.eyeToBg_0.data_0[i32(0)][i32(0)], B_0.eyeToBg_0.data_0[i32(0)][i32(1)], B_0.eyeToBg_0.data_0[i32(0)][i32(2)], B_0.eyeToBg_0.data_0[i32(0)][i32(3)], B_0.eyeToBg_0.data_0[i32(1)][i32(0)], B_0.eyeToBg_0.data_0[i32(1)][i32(1)], B_0.eyeToBg_0.data_0[i32(1)][i32(2)], B_0.eyeToBg_0.data_0[i32(1)][i32(3)], B_0.eyeToBg_0.data_0[i32(2)][i32(0)], B_0.eyeToBg_0.data_0[i32(2)][i32(1)], B_0.eyeToBg_0.data_0[i32(2)][i32(2)], B_0.eyeToBg_0.data_0[i32(2)][i32(3)], B_0.eyeToBg_0.data_0[i32(3)][i32(0)], B_0.eyeToBg_0.data_0[i32(3)][i32(1)], B_0.eyeToBg_0.data_0[i32(3)][i32(2)], B_0.eyeToBg_0.data_0[i32(3)][i32(3)])) * (vec4<f32>(select(vec3<f32>((_S36.ndc_2.x + B_0.offset_0.x) / B_0.projX_0, (_S36.ndc_2.y + B_0.offset_0.y) / B_0.projY_0, -1.0f), vec3<f32>(0.0f, 0.0f, -1.0f), (B_0.ortho_0) != u32(0)), 0.0f)))).xyz);
    var _S38 : f32 = _S37.y;
    var _S39 : f32 = acos(clamp(_S38, -1.0f, 1.0f));
    var angle_0 : f32;
    if((B_0.capture_0) != u32(0))
    {
        angle_0 = atan2(length(_S37.xz), _S38);
    }
    else
    {
        angle_0 = _S39;
    }
    var _S40 : vec3<f32> = vec3<f32>(0.0f);
    var color_0 : vec3<f32>;
    if(((B_0.nSky_0) > u32(0)))
    {
        color_0 = ramp_0(angle_0, false);
    }
    else
    {
        color_0 = _S40;
    }
    if(((B_0.nGround_0) > u32(0)))
    {
        var _S41 : f32 = 3.1415927410125732f - angle_0;
        if((_S41 <= select(0.0f, B_0.ground_0[B_0.nGroundAng_0].w, ((B_0.nGroundAng_0) > u32(0)))))
        {
            color_0 = ramp_0(_S41, true);
        }
    }
    var _S42 : CubeLookup_0 = cubeFaceUv_0(_S37);
    var _S43 : vec4<f32> = vec4<f32>(0.0f);
    var _S44 : vec4<f32> = B_0.faces_0[_S42.face_0];
    var image_0 : vec4<f32>;
    if((B_0.faces_0[_S42.face_0].w) != 0.0f)
    {
        var _S45 : f32 = _S44.y;
        var _S46 : f32 = wrapf_0(_S42.uv_0.x, B_0.faceWrap_0[_S42.face_0].x, _S45) * _S45 - 0.5f;
        var _S47 : f32 = _S44.z;
        var _S48 : f32 = wrapf_0(_S42.uv_0.y, B_0.faceWrap_0[_S42.face_0].y, _S47) * _S47 - 0.5f;
        var _S49 : u32 = B_0.faceWrap_0[_S42.face_0].z;
        var _S50 : bool;
        if(_S49 == u32(3))
        {
            _S50 = true;
        }
        else
        {
            _S50 = _S49 == u32(4);
        }
        if(_S50)
        {
            var _S51 : vec4<f32> = faceTexel_0(_S42.face_0, i32(floor(_S46 + 0.5f)), i32(floor(_S48 + 0.5f)));
            image_0 = _S51;
        }
        else
        {
            var _S52 : i32 = i32(floor(_S46));
            var _S53 : i32 = i32(floor(_S48));
            var _S54 : f32 = _S46 - f32(_S52);
            var _S55 : f32 = _S48 - f32(_S53);
            var _S56 : vec4<f32> = faceTexel_0(_S42.face_0, _S52, _S53);
            var _S57 : i32 = _S52 + i32(1);
            var _S58 : vec4<f32> = faceTexel_0(_S42.face_0, _S57, _S53);
            var _S59 : vec4<f32> = vec4<f32>(_S54);
            var _S60 : vec4<f32> = mix(_S56, _S58, _S59);
            var _S61 : i32 = _S53 + i32(1);
            var _S62 : vec4<f32> = faceTexel_0(_S42.face_0, _S52, _S61);
            var _S63 : vec4<f32> = faceTexel_0(_S42.face_0, _S57, _S61);
            image_0 = mix(_S60, mix(_S62, _S63, _S59), vec4<f32>(_S55));
        }
    }
    else
    {
        image_0 = _S43;
    }
    var _S64 : f32 = clamp(image_0.w, 0.0f, 1.0f);
    var _S65 : f32 = 1.0f - _S64;
    var _S66 : pixelOutput_0 = pixelOutput_0( vec4<f32>(color_0 * vec3<f32>(B_0.opacity_0) * vec3<f32>(_S65) + image_0.xyz * vec3<f32>(_S64), select(1.0f - (1.0f - B_0.opacity_0) * _S65, 1.0f, (B_0.opaquePanorama_0) != u32(0))) );
    return _S66;
}

