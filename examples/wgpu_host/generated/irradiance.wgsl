struct Faces_std140_0
{
    @align(16) image_0 : array<vec4<u32>, i32(6)>,
};

@binding(3) @group(0) var<uniform> images_0 : Faces_std140_0;
@binding(0) @group(0) var cube_0 : texture_2d_array<f32>;

@binding(1) @group(0) var<storage, read_write> columns_0 : array<array<vec4<f32>, i32(9)>>;

@binding(2) @group(0) var<storage, read_write> coefficients_0 : array<vec4<f32>>;

fn srgbToLinear_0( c_0 : vec3<f32>) -> vec3<f32>
{
    return select(pow((c_0 + vec3<f32>(0.054999999701976776f)) / vec3<f32>(1.0549999475479126f), vec3<f32>(2.4000000953674316f)), c_0 / vec3<f32>(12.920000076293945f), (c_0 <= vec3<f32>(0.040449999272823334f)));
}

fn shBasis_0( d_0 : vec3<f32>,  _S1 : ptr<function, array<f32, i32(9)>>)
{
    var _S2 : f32 = d_0.y;
    var _S3 : f32 = 0.48860299587249756f * _S2;
    var _S4 : f32 = d_0.z;
    var _S5 : f32 = 0.48860299587249756f * _S4;
    var _S6 : f32 = d_0.x;
    var _S7 : f32 = 0.48860299587249756f * _S6;
    var _S8 : f32 = 1.0925480127334595f * _S6;
    var _S9 : f32 = _S8 * _S2;
    var _S10 : f32 = 1.0925480127334595f * _S2 * _S4;
    var _S11 : f32 = 0.31539198756217957f * (3.0f * _S4 * _S4 - 1.0f);
    var _S12 : f32 = _S8 * _S4;
    var _S13 : f32 = 0.54627400636672974f * (_S6 * _S6 - _S2 * _S2);
    (*_S1)[i32(0)] = 0.28209498524665833f;
    (*_S1)[i32(1)] = _S3;
    (*_S1)[i32(2)] = _S5;
    (*_S1)[i32(3)] = _S7;
    (*_S1)[i32(4)] = _S9;
    (*_S1)[i32(5)] = _S10;
    (*_S1)[i32(6)] = _S11;
    (*_S1)[i32(7)] = _S12;
    (*_S1)[i32(8)] = _S13;
    return;
}

fn size_0( image_1 : texture_2d_array<f32>) -> vec3<i32>
{
    var w_0 : u32;
    var h_0 : u32;
    var layers_0 : u32;
    {var dim = textureDimensions((image_1));((w_0)) = dim.x;((h_0)) = dim.y;((layers_0)) = textureNumLayers((image_1));};
    return vec3<i32>(i32(w_0), i32(h_0), i32(layers_0));
}

@compute
@workgroup_size(64, 1, 1)
fn project(@builtin(global_invocation_id) id_0 : vec3<u32>)
{
    var k_0 : u32;
    var _S14 : u32 = id_0.y;
    var _S15 : vec2<u32> = images_0.image_0[_S14].yz;
    var _S16 : u32 = id_0.x;
    if((_S16 >= (_S15.x)))
    {
        return;
    }
    var _S17 : vec3<f32> = vec3<f32>(0.0f);
    var sum_0 : array<vec3<f32>, i32(9)>;
    sum_0[i32(0)] = _S17;
    sum_0[i32(1)] = _S17;
    sum_0[i32(2)] = _S17;
    sum_0[i32(3)] = _S17;
    sum_0[i32(4)] = _S17;
    sum_0[i32(5)] = _S17;
    sum_0[i32(6)] = _S17;
    sum_0[i32(7)] = _S17;
    sum_0[i32(8)] = _S17;
    var _S18 : vec2<u32> = (_S15 + vec2<u32>(u32(15))) / _S15;
    var _S19 : vec2<u32> = _S15 * _S18;
    var i_0 : u32 = u32(0);
    loop
    {
        var _S20 : u32 = _S18.x;
        var _S21 : u32 = _S19.y;
        if((i_0 < (_S20 * _S21)))
        {
        }
        else
        {
            break;
        }
        var _S22 : u32 = _S16 * _S20;
        var _S23 : u32 = i_0 % _S20;
        var _S24 : u32 = _S22 + _S23;
        var _S25 : u32 = i_0 / _S20;
        var _S26 : u32 = _S19.x;
        var _S27 : f32 = 2.0f * (f32(_S24) + 0.5f) / f32(_S26) - 1.0f;
        var _S28 : f32 = 2.0f * (f32(_S25) + 0.5f) / f32(_S21) - 1.0f;
        var d_1 : vec3<f32>;
        switch(_S14)
        {
        case u32(0):
            {
                d_1 = vec3<f32>(_S27, _S28, -1.0f);
            }
        case u32(1):
            {
                d_1 = vec3<f32>(- _S27, _S28, 1.0f);
            }
        case u32(2):
            {
                d_1 = vec3<f32>(1.0f, _S28, _S27);
            }
        case u32(3):
            {
                d_1 = vec3<f32>(-1.0f, _S28, - _S27);
            }
        case u32(4):
            {
                d_1 = vec3<f32>(_S27, 1.0f, _S28);
            }
        default :
            {
                d_1 = vec3<f32>(_S27, -1.0f, - _S28);
            }
        }
        var _S29 : f32 = 1.0f + _S27 * _S27 + _S28 * _S28;
        var _S30 : f32 = 4.0f / f32(_S26 * _S21) / (_S29 * sqrt(_S29));
        var _S31 : i32 = i32(_S16);
        var _S32 : u32 = _S25 / _S18.y;
        var _S33 : vec4<i32> = vec4<i32>(vec2<i32>(_S31, i32(_S32)), i32(_S14), i32(0));
        var _S34 : vec3<f32> = srgbToLinear_0((textureLoad((cube_0), ((_S33)).xy, i32(((_S33)).z), ((_S33)).w)).xyz);
        var _S35 : array<f32, i32(9)>;
        shBasis_0(d_1 / vec3<f32>(length(d_1)), &(_S35));
        var _S36 : array<f32, i32(9)> = _S35;
        k_0 = u32(0);
        loop
        {
            if((k_0 < u32(9)))
            {
            }
            else
            {
                break;
            }
            sum_0[k_0] = sum_0[k_0] + _S34 * vec3<f32>(_S36[k_0]) * vec3<f32>(_S30);
            k_0 = k_0 + u32(1);
        }
        i_0 = i_0 + u32(1);
    }
    var _S37 : u32 = _S14 * u32(size_0(cube_0).x) + _S16;
    k_0 = u32(0);
    loop
    {
        if((k_0 < u32(9)))
        {
        }
        else
        {
            break;
        }
        columns_0[_S37][k_0] = vec4<f32>(sum_0[k_0], 0.0f);
        k_0 = k_0 + u32(1);
    }
    return;
}

fn elements_0() -> u32
{
    var _S38 : vec2<u32> = vec2<u32>(arrayLength(&columns_0), 144);
    return _S38.x;
}

@compute
@workgroup_size(9, 1, 1)
fn convolve(@builtin(local_invocation_index) k_1 : u32)
{
    var _S39 : vec4<f32> = vec4<f32>(0.0f);
    var i_1 : u32 = u32(0);
    var sum_1 : vec4<f32> = _S39;
    loop
    {
        var _S40 : u32 = elements_0();
        if((i_1 < _S40))
        {
        }
        else
        {
            break;
        }
        var sum_2 : vec4<f32> = sum_1 + columns_0[i_1][k_1];
        i_1 = i_1 + u32(1);
        sum_1 = sum_2;
    }
    coefficients_0[k_1] = sum_1 * vec4<f32>(select(select(0.25f, 0.66666668653488159f, (k_1 < u32(4))), 1.0f, k_1 == u32(0)));
    return;
}

