@binding(0) @group(0) var layers_0 : texture_2d_array<f32>;

struct Sizes_std140_0
{
    @align(16) faces_0 : array<vec4<f32>, i32(6)>,
};

@binding(1) @group(0) var<uniform> sizes_0 : Sizes_std140_0;
fn fullscreen_0( i_0 : u32) -> vec4<f32>
{
    return vec4<f32>(vec2<f32>(f32((((i_0 << (u32(1)))) & (u32(2)))), f32((i_0 & (u32(2))))) * vec2<f32>(2.0f) - vec2<f32>(1.0f), 0.0f, 1.0f);
}

struct Varyings_0
{
    @builtin(position) position_0 : vec4<f32>,
    @interpolate(flat) @location(0) face_0 : u32,
};

fn Varyings_x24init_0( position_1 : vec4<f32>,  face_1 : u32) -> Varyings_0
{
    var _S1 : Varyings_0;
    _S1.position_0 = position_1;
    _S1.face_0 = face_1;
    return _S1;
}

@vertex
fn vs(@builtin(vertex_index) i_1 : u32, @builtin(instance_index) face_2 : u32) -> Varyings_0
{
    return Varyings_x24init_0(fullscreen_0(i_1), face_2);
}

struct CubeLookup_0
{
     uv_0 : vec2<f32>,
     face_3 : u32,
};

fn CubeLookup_x24init_0( uv_1 : vec2<f32>,  face_4 : u32) -> CubeLookup_0
{
    var _S2 : CubeLookup_0;
    _S2.uv_0 = uv_1;
    _S2.face_3 = face_4;
    return _S2;
}

fn cubeFaceUv_0( dir_0 : vec3<f32>) -> CubeLookup_0
{
    var _S3 : vec3<f32> = abs(dir_0);
    var _S4 : f32 = _S3.z;
    var _S5 : f32 = _S3.x;
    var _S6 : bool;
    if((_S4 >= _S5))
    {
        _S6 = (_S4 >= (_S3.y));
    }
    else
    {
        _S6 = false;
    }
    var uv_2 : vec2<f32>;
    var face_5 : u32;
    if(_S6)
    {
        var _S7 : f32 = dir_0.x / _S4;
        var _S8 : f32 = dir_0.y / _S4;
        if(((dir_0.z) < 0.0f))
        {
            uv_2 = vec2<f32>(_S7, _S8);
            face_5 = u32(0);
        }
        else
        {
            uv_2 = vec2<f32>(- _S7, _S8);
            face_5 = u32(1);
        }
    }
    else
    {
        var _S9 : f32 = _S3.y;
        if((_S5 >= _S9))
        {
            var _S10 : f32 = - dir_0.z / _S5;
            var _S11 : f32 = dir_0.y / _S5;
            if(((dir_0.x) > 0.0f))
            {
                uv_2 = vec2<f32>(- _S10, _S11);
                face_5 = u32(2);
            }
            else
            {
                uv_2 = vec2<f32>(_S10, _S11);
                face_5 = u32(3);
            }
        }
        else
        {
            var _S12 : f32 = dir_0.x / _S9;
            var _S13 : f32 = - dir_0.z / _S9;
            if(((dir_0.y) > 0.0f))
            {
                uv_2 = vec2<f32>(_S12, - _S13);
                face_5 = u32(4);
            }
            else
            {
                uv_2 = vec2<f32>(_S12, _S13);
                face_5 = u32(5);
            }
        }
    }
    var _S14 : vec2<f32> = vec2<f32>(0.5f);
    return CubeLookup_x24init_0(uv_2 * _S14 + _S14, face_5);
}

struct pixelOutput_0
{
    @location(0) output_0 : vec4<f32>,
};

struct pixelInput_0
{
    @interpolate(flat) @location(0) face_6 : u32,
};

@fragment
fn fs( _S15 : pixelInput_0, @builtin(position) position_2 : vec4<f32>) -> pixelOutput_0
{
    var w_0 : u32;
    var h_0 : u32;
    var n_0 : u32;
    {var dim = textureDimensions((layers_0));((w_0)) = dim.x;((h_0)) = dim.y;((n_0)) = textureNumLayers((layers_0));};
    var _S16 : f32 = f32(max(w_0, h_0));
    var _S17 : f32 = position_2.x / _S16 * 2.0f - 1.0f;
    var _S18 : f32 = position_2.y / _S16 * 2.0f - 1.0f;
    var dir_1 : vec3<f32>;
    switch(_S15.face_6)
    {
    case u32(0):
        {
            dir_1 = vec3<f32>(1.0f, - _S18, - _S17);
        }
    case u32(1):
        {
            dir_1 = vec3<f32>(-1.0f, - _S18, _S17);
        }
    case u32(2):
        {
            dir_1 = vec3<f32>(_S17, 1.0f, _S18);
        }
    case u32(3):
        {
            dir_1 = vec3<f32>(_S17, -1.0f, - _S18);
        }
    case u32(4):
        {
            dir_1 = vec3<f32>(_S17, - _S18, 1.0f);
        }
    default :
        {
            dir_1 = vec3<f32>(- _S17, - _S18, -1.0f);
        }
    }
    var _S19 : CubeLookup_0 = cubeFaceUv_0(dir_1);
    var _S20 : vec4<f32> = sizes_0.faces_0[_S19.face_3];
    if((sizes_0.faces_0[_S19.face_3].z) == 0.0f)
    {
        var _S21 : pixelOutput_0 = pixelOutput_0( vec4<f32>(1.0f) );
        return _S21;
    }
    var _S22 : vec2<f32> = _S20.xy;
    var _S23 : vec4<i32> = vec4<i32>(clamp(vec2<i32>(floor(_S19.uv_0 * _S22)), vec2<i32>(i32(0)), vec2<i32>(_S22) - vec2<i32>(i32(1))), i32(_S19.face_3), i32(0));
    var _S24 : pixelOutput_0 = pixelOutput_0( (textureLoad((layers_0), ((_S23)).xy, i32(((_S23)).z), ((_S23)).w)) );
    return _S24;
}

