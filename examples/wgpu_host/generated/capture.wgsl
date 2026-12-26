@binding(0) @group(0) var color_0 : texture_2d<f32>;

@binding(2) @group(0) var<uniform> params_0 : vec4<f32>;
@binding(1) @group(0) var depth_0 : texture_depth_2d;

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

fn size_0( image_0 : texture_2d<f32>) -> vec2<i32>
{
    var w_0 : u32;
    var h_0 : u32;
    {var dim = textureDimensions((image_0));((w_0)) = dim.x;((h_0)) = dim.y;};
    return vec2<i32>(i32(w_0), i32(h_0));
}

struct pixelOutput_0
{
    @location(0) output_1 : vec4<f32>,
};

@fragment
fn store(@builtin(position) p_0 : vec4<f32>) -> pixelOutput_0
{
    var _S2 : vec3<i32> = vec3<i32>(vec2<i32>(i32(p_0.x), size_0(color_0).y - i32(1) - i32(p_0.y)), i32(0));
    var c_0 : vec4<f32> = (textureLoad((color_0), ((_S2)).xy, ((_S2)).z));
    var _S3 : vec4<f32> = params_0;
    var _S4 : f32 = params_0.z;
    var _S5 : bool;
    if(_S4 == 0.0f)
    {
        var _S6 : f32 = (textureLoad((depth_0), ((_S2)).xy, ((_S2)).z));
        var _S7 : f32 = 1.0f - _S6;
        var _S8 : f32 = _S3.w;
        if((_S8 <= 0.0f))
        {
            _S5 = (_S6 > 0.0f);
        }
        else
        {
            _S5 = false;
        }
        var distance_0 : f32;
        if(_S5)
        {
            var _S9 : f32 = _S3.x;
            var _S10 : f32 = _S9 * _S7;
            var _S11 : f32 = _S3.y;
            distance_0 = min(1.0f, _S10 / select(_S10 + _S11 * _S6, (_S11 - _S9) * _S6, (_S8 < 0.0f)));
        }
        else
        {
            distance_0 = _S7;
        }
        var _S12 : pixelOutput_0 = pixelOutput_0( vec4<f32>(vec3<f32>((floor(distance_0 * 255.0f + 0.5f) / 255.0f)), 1.0f) );
        return _S12;
    }
    if((_S4 <= 2.0f))
    {
        c_0 = vec4<f32>(c_0.xxx, c_0.w);
    }
    if(_S4 == 1.0f)
    {
        _S5 = true;
    }
    else
    {
        _S5 = _S4 == 3.0f;
    }
    if(_S5)
    {
        c_0[i32(3)] = 1.0f;
    }
    var _S13 : pixelOutput_0 = pixelOutput_0( c_0 );
    return _S13;
}

struct pixelOutput_1
{
    @location(0) output_2 : vec4<f32>,
};

@fragment
fn mip(@builtin(position) p_1 : vec4<f32>) -> pixelOutput_1
{
    var _S14 : vec2<i32> = vec2<i32>(p_1.xy) * vec2<i32>(i32(2));
    var _S15 : vec2<i32> = size_0(color_0) - vec2<i32>(i32(1));
    var _S16 : vec4<f32> = vec4<f32>(0.0f);
    var y_0 : i32 = i32(0);
    var sum_0 : vec4<f32> = _S16;
    loop
    {
        if((y_0 < i32(2)))
        {
        }
        else
        {
            break;
        }
        var x_0 : i32 = i32(0);
        loop
        {
            if((x_0 < i32(2)))
            {
            }
            else
            {
                break;
            }
            var _S17 : vec3<i32> = vec3<i32>(min(_S15, _S14 + vec2<i32>(x_0, y_0)), i32(0));
            var sum_1 : vec4<f32> = sum_0 + round((textureLoad((color_0), ((_S17)).xy, ((_S17)).z)) * vec4<f32>(255.0f));
            x_0 = x_0 + i32(1);
            sum_0 = sum_1;
        }
        y_0 = y_0 + i32(1);
    }
    var _S18 : pixelOutput_1 = pixelOutput_1( floor((sum_0 + vec4<f32>(2.0f)) * vec4<f32>(0.25f)) / vec4<f32>(255.0f) );
    return _S18;
}

fn storedBytes_0( c_1 : vec4<f32>) -> vec4<f32>
{
    var _S19 : vec4<f32> = vec4<f32>(255.0f);
    return floor(clamp(c_1, vec4<f32>(0.0f), vec4<f32>(1.0f)) * _S19 + vec4<f32>(0.5f)) / _S19;
}

struct pixelOutput_2
{
    @location(0) output_3 : vec4<f32>,
};

@fragment
fn quantize(@builtin(position) p_2 : vec4<f32>) -> pixelOutput_2
{
    var _S20 : vec3<i32> = vec3<i32>(vec2<i32>(p_2.xy), i32(0));
    var _S21 : pixelOutput_2 = pixelOutput_2( storedBytes_0((textureLoad((color_0), ((_S20)).xy, ((_S20)).z))) );
    return _S21;
}

