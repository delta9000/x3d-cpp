@binding(4) @group(0) var scene_0 : texture_multisampled_2d<f32>;

@binding(5) @group(0) var depths_0 : texture_depth_multisampled_2d;

struct _MatrixStorage_float4x4std140_0
{
    @align(16) data_0 : array<vec4<f32>, i32(4)>,
};

struct Frame_std140_0
{
    @align(16) view_0 : _MatrixStorage_float4x4std140_0,
    @align(16) proj_0 : _MatrixStorage_float4x4std140_0,
    @align(16) counts_0 : vec4<u32>,
    @align(16) viewport_0 : vec4<f32>,
};

@binding(0) @group(0) var<uniform> F_0 : Frame_std140_0;
@binding(2) @group(0) var<storage, read> grid_0 : array<u32>;

@binding(3) @group(0) var<storage, read> pairs_0 : array<vec2<u32>>;

struct Splat_std430_0
{
    @align(16) centre_0 : vec2<f32>,
    @align(8) depth_0 : f32,
    @align(4) radius_0 : f32,
    @align(16) conic_0 : vec3<f32>,
    @align(16) color_0 : vec4<f32>,
};

@binding(1) @group(0) var<storage, read> splats_0 : array<Splat_std430_0>;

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

fn toLinear_0( c_0 : vec3<f32>) -> vec3<f32>
{
    var _S2 : vec3<f32> = (c_0 + vec3<f32>(0.054999999701976776f)) / vec3<f32>(1.0549999475479126f);
    var _S3 : vec3<f32> = pow(_S2, vec3<f32>(0.40000000596046448f));
    var _S4 : vec3<f32> = _S2 * _S2;
    return select(_S4 * (_S3 + (_S4 / (_S3 * _S3 * _S3 * _S3) - _S3) * vec3<f32>(0.20000000298023224f)), c_0 / vec3<f32>(12.920000076293945f), (c_0 <= vec3<f32>(0.040449999272823334f)));
}

fn decoded_0( c_1 : vec3<f32>) -> vec3<f32>
{
    return toLinear_0(c_1);
}

fn gaussian_0( power_0 : f32) -> f32
{
    var _S5 : u32 = u32(0.5f - power_0 / 0.69314718246459961f);
    var _S6 : f32 = power_0 + f32(_S5) * 0.69314718246459961f;
    return (((((((0.00019841270113829523f * _S6 + 0.0013888889225199819f) * _S6 + 0.0083333337679505348f) * _S6 + 0.041666667908430099f) * _S6 + 0.1666666716337204f) * _S6 + 0.5f) * _S6 + 1.0f) * _S6 + 1.0f) / f32((u32(1) << (_S5)));
}

fn linearToSrgbUnbounded_0( c_2 : vec3<f32>) -> vec3<f32>
{
    return select(vec3<f32>(1.0549999475479126f) * pow(c_2, vec3<f32>(0.4166666567325592f)) - vec3<f32>(0.054999999701976776f), c_2 * vec3<f32>(12.920000076293945f), (c_2 < vec3<f32>(0.0031308000907301903f)));
}

fn encoded_0( c_3 : vec3<f32>) -> vec3<f32>
{
    return linearToSrgbUnbounded_0(c_3);
}

fn composite_0( pos_0 : vec2<f32>,  bg_0 : vec4<f32>,  depth_1 : f32) -> vec4<f32>
{
    var _S7 : vec2<f32> = floor(pos_0) + vec2<f32>(0.5f) - F_0.viewport_0.zw;
    var _S8 : vec2<f32> = vec2<f32>(_S7.x, F_0.viewport_0.y - _S7.y);
    var _S9 : bool;
    if((any(((_S8 < vec2<f32>(0.0f))))))
    {
        _S9 = true;
    }
    else
    {
        _S9 = (any(((_S8 >= (F_0.viewport_0.xy)))));
    }
    if(_S9)
    {
        return bg_0;
    }
    var _S10 : vec2<u32> = (vec2<u32>(_S8) >> (vec2<u32>(grid_0[u32(0)])));
    var _S11 : u32 = u32(28) + u32(2) * (_S10.y * grid_0[u32(1)] + _S10.x);
    var _S12 : u32 = grid_0[_S11];
    var _S13 : u32 = grid_0[_S11 + u32(1)];
    var dst_0 : vec4<f32> = vec4<f32>(decoded_0(bg_0.xyz), bg_0.w);
    var j_0 : u32 = _S12;
    loop
    {
        if((j_0 < _S13))
        {
        }
        else
        {
            break;
        }
        var _S14 : Splat_std430_0 = splats_0[pairs_0[j_0].y];
        var _S15 : vec2<f32> = _S8 - _S14.centre_0;
        if(((_S14.depth_0) <= depth_1))
        {
            _S9 = true;
        }
        else
        {
            _S9 = (any((((abs(_S15)) > vec2<f32>(_S14.radius_0)))));
        }
        if(_S9)
        {
            j_0 = j_0 + u32(1);
            continue;
        }
        var _S16 : f32 = _S15.x;
        var _S17 : f32 = _S15.y;
        var _S18 : f32 = -0.5f * (_S14.conic_0.x * _S16 * _S16 + 2.0f * _S14.conic_0.y * _S16 * _S17 + _S14.conic_0.z * _S17 * _S17);
        var _S19 : bool;
        if((_S18 > 0.0f))
        {
            _S19 = true;
        }
        else
        {
            _S19 = (_S18 < -4.5f);
        }
        if(_S19)
        {
            j_0 = j_0 + u32(1);
            continue;
        }
        var _S20 : f32 = min(0.99000000953674316f, _S14.color_0.w * gaussian_0(_S18));
        var dst_1 : vec4<f32>;
        if((_S20 >= 0.0039215688593685627f))
        {
            dst_1 = vec4<f32>(_S14.color_0.xyz, 1.0f) * vec4<f32>(_S20) + dst_0 * vec4<f32>((1.0f - _S20));
        }
        else
        {
            dst_1 = dst_0;
        }
        dst_0 = dst_1;
        j_0 = j_0 + u32(1);
    }
    var _S21 : vec4<f32> = vec4<f32>(255.0f);
    return floor(vec4<f32>(encoded_0(dst_0.xyz), dst_0.w) * _S21 + vec4<f32>(0.5f)) / _S21;
}

struct pixelOutput_0
{
    @location(0) output_1 : vec4<f32>,
};

@fragment
fn fs(@builtin(position) pos_1 : vec4<f32>, @builtin(sample_index) k_0 : u32) -> pixelOutput_0
{
    var _S22 : vec2<f32> = pos_1.xy;
    var _S23 : vec2<i32> = vec2<i32>(_S22);
    var _S24 : i32 = i32(k_0);
    var _S25 : pixelOutput_0 = pixelOutput_0( composite_0(_S22, (textureLoad((scene_0), (_S23), (_S24))), (textureLoad((depths_0), (_S23), (_S24)))) );
    return _S25;
}

