@binding(0) @group(0) var samples_0 : texture_multisampled_2d<f32>;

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

struct pixelOutput_0
{
    @location(0) output_1 : vec4<f32>,
};

@fragment
fn fs(@builtin(position) p_0 : vec4<f32>) -> pixelOutput_0
{
    var _S2 : vec4<f32> = vec4<f32>(0.0f);
    var i_2 : i32 = i32(0);
    var sum_0 : vec4<f32> = _S2;
    loop
    {
        if((i_2 < i32(4)))
        {
        }
        else
        {
            break;
        }
        var sum_1 : vec4<f32> = sum_0 + floor(saturate((textureLoad((samples_0), (vec2<i32>(p_0.xy)), (i_2)))) * vec4<f32>(255.0f) + vec4<f32>(0.5f));
        i_2 = i_2 + i32(1);
        sum_0 = sum_1;
    }
    var _S3 : pixelOutput_0 = pixelOutput_0( floor((sum_0 + vec4<f32>(2.0f)) * vec4<f32>(0.25f)) / vec4<f32>(255.0f) );
    return _S3;
}

fn storedBytes_0( c_0 : vec4<f32>) -> vec4<f32>
{
    var _S4 : vec4<f32> = vec4<f32>(255.0f);
    return floor(clamp(c_0, vec4<f32>(0.0f), vec4<f32>(1.0f)) * _S4 + vec4<f32>(0.5f)) / _S4;
}

struct pixelOutput_1
{
    @location(0) output_2 : vec4<f32>,
};

@fragment
fn quantize(@builtin(position) p_1 : vec4<f32>, @builtin(sample_index) i_3 : u32) -> pixelOutput_1
{
    var _S5 : pixelOutput_1 = pixelOutput_1( storedBytes_0((textureLoad((samples_0), (vec2<i32>(p_1.xy)), (i32(i_3))))) );
    return _S5;
}

