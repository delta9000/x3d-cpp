@binding(1) @group(0) var<storage, read> order_0 : array<vec2<u32>>;

struct Splat_std430_0
{
    @align(16) centre_0 : vec2<f32>,
    @align(8) depth_0 : f32,
    @align(4) radius_0 : f32,
    @align(16) conic_0 : vec3<f32>,
    @align(16) color_0 : vec4<f32>,
};

@binding(6) @group(0) var<storage, read_write> output_0 : array<Splat_std430_0>;

@binding(2) @group(0) var<storage, read> centres_0 : array<vec4<f32>>;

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
struct Shape_std430_0
{
    @align(16) s0_0 : vec4<f32>,
    @align(16) s1_0 : vec2<f32>,
    @align(8) placement_0 : u32,
    @align(4) sh_0 : u32,
};

@binding(3) @group(0) var<storage, read> shapes_0 : array<Shape_std430_0>;

struct Placement_std430_0
{
    @align(16) a0_0 : vec4<f32>,
    @align(16) a1_0 : vec4<f32>,
    @align(16) a2_0 : vec4<f32>,
};

@binding(4) @group(0) var<storage, read> placements_0 : array<Placement_std430_0>;

@binding(5) @group(0) var<storage, read> sh_1 : array<f32>;

struct Splat_0
{
     centre_0 : vec2<f32>,
     depth_0 : f32,
     radius_0 : f32,
     conic_0 : vec3<f32>,
     color_0 : vec4<f32>,
};

fn Splat_x24init_0( centre_1 : vec2<f32>,  depth_1 : f32,  radius_1 : f32,  conic_1 : vec3<f32>,  color_1 : vec4<f32>) -> Splat_0
{
    var _S1 : Splat_0;
    _S1.centre_0 = centre_1;
    _S1.depth_0 = depth_1;
    _S1.radius_0 = radius_1;
    _S1.conic_0 = conic_1;
    _S1.color_0 = color_1;
    return _S1;
}

fn toLinear_0( c_0 : vec3<f32>) -> vec3<f32>
{
    var _S2 : vec3<f32> = (c_0 + vec3<f32>(0.054999999701976776f)) / vec3<f32>(1.0549999475479126f);
    var _S3 : vec3<f32> = pow(_S2, vec3<f32>(0.40000000596046448f));
    var _S4 : vec3<f32> = _S2 * _S2;
    return select(_S4 * (_S3 + (_S4 / (_S3 * _S3 * _S3 * _S3) - _S3) * vec3<f32>(0.20000000298023224f)), c_0 / vec3<f32>(12.920000076293945f), (c_0 <= vec3<f32>(0.040449999272823334f)));
}

fn lodLinear_0( c_1 : vec3<f32>) -> vec3<f32>
{
    var _S5 : vec3<f32> = (c_1 + vec3<f32>(0.054999999701976776f)) * vec3<f32>(0.94786733388900757f);
    var _S6 : vec3<f32> = sqrt(_S5);
    var _S7 : vec3<f32> = (_S6 + sqrt(_S6)) * vec3<f32>(0.5f);
    var i_0 : i32 = i32(0);
    var y_0 : vec3<f32> = _S7;
    loop
    {
        if((i_0 < i32(4)))
        {
        }
        else
        {
            break;
        }
        var y_1 : vec3<f32> = y_0 + (_S5 * _S5 / (y_0 * y_0 * y_0 * y_0) - y_0) * vec3<f32>(0.20000000298023224f);
        i_0 = i_0 + i32(1);
        y_0 = y_1;
    }
    return select(_S5 * _S5 * y_0, c_1 / vec3<f32>(12.920000076293945f), (c_1 <= vec3<f32>(0.040449999272823334f)));
}

fn projected_0( i_1 : u32) -> Splat_0
{
    var _S8 : vec3<f32> = vec3<f32>(0.0f);
    var _S9 : Splat_0 = Splat_x24init_0(vec2<f32>(0.0f), 0.0f, 0.0f, _S8, vec4<f32>(0.0f));
    var _S10 : u32 = order_0[i_1].y;
    var _S11 : vec4<f32> = centres_0[_S10];
    var _S12 : f32 = F_0.viewport_0.x;
    var _S13 : f32 = F_0.viewport_0.y;
    var _S14 : vec3<f32> = _S11.xyz;
    var _S15 : vec3<f32> = (((mat4x4<f32>(F_0.view_0.data_0[i32(0)][i32(0)], F_0.view_0.data_0[i32(0)][i32(1)], F_0.view_0.data_0[i32(0)][i32(2)], F_0.view_0.data_0[i32(0)][i32(3)], F_0.view_0.data_0[i32(1)][i32(0)], F_0.view_0.data_0[i32(1)][i32(1)], F_0.view_0.data_0[i32(1)][i32(2)], F_0.view_0.data_0[i32(1)][i32(3)], F_0.view_0.data_0[i32(2)][i32(0)], F_0.view_0.data_0[i32(2)][i32(1)], F_0.view_0.data_0[i32(2)][i32(2)], F_0.view_0.data_0[i32(2)][i32(3)], F_0.view_0.data_0[i32(3)][i32(0)], F_0.view_0.data_0[i32(3)][i32(1)], F_0.view_0.data_0[i32(3)][i32(2)], F_0.view_0.data_0[i32(3)][i32(3)])) * (vec4<f32>(_S14, 1.0f)))).xyz;
    var _S16 : bool;
    if(((- _S15.z) <= 0.0f))
    {
        _S16 = true;
    }
    else
    {
        _S16 = ((_S11.w) <= 0.0f);
    }
    if(_S16)
    {
        return _S9;
    }
    var _S17 : vec4<f32> = (((mat4x4<f32>(F_0.proj_0.data_0[i32(0)][i32(0)], F_0.proj_0.data_0[i32(0)][i32(1)], F_0.proj_0.data_0[i32(0)][i32(2)], F_0.proj_0.data_0[i32(0)][i32(3)], F_0.proj_0.data_0[i32(1)][i32(0)], F_0.proj_0.data_0[i32(1)][i32(1)], F_0.proj_0.data_0[i32(1)][i32(2)], F_0.proj_0.data_0[i32(1)][i32(3)], F_0.proj_0.data_0[i32(2)][i32(0)], F_0.proj_0.data_0[i32(2)][i32(1)], F_0.proj_0.data_0[i32(2)][i32(2)], F_0.proj_0.data_0[i32(2)][i32(3)], F_0.proj_0.data_0[i32(3)][i32(0)], F_0.proj_0.data_0[i32(3)][i32(1)], F_0.proj_0.data_0[i32(3)][i32(2)], F_0.proj_0.data_0[i32(3)][i32(3)])) * (vec4<f32>(_S15, 1.0f))));
    var _S18 : f32 = _S17.w;
    if((_S18 <= 0.0f))
    {
        return _S9;
    }
    var _S19 : vec3<f32> = vec3<f32>(_S17.xy / vec2<f32>(_S18), _S17.z * (1.0f / _S18));
    var _S20 : f32 = _S19.z;
    if((_S20 > 0.0f))
    {
        _S16 = (_S20 <= 1.0f);
    }
    else
    {
        _S16 = false;
    }
    if(!_S16)
    {
        return _S9;
    }
    var _S21 : f32 = (_S19.x * 0.5f + 0.5f) * _S12;
    var _S22 : f32 = (_S19.y * 0.5f + 0.5f) * _S13;
    var _S23 : mat3x3<f32> = mat3x3<f32>(F_0.view_0.data_0[i32(0)].xyz, F_0.view_0.data_0[i32(1)].xyz, F_0.view_0.data_0[i32(2)].xyz);
    var _S24 : Shape_std430_0 = shapes_0[_S10];
    var _S25 : f32 = _S24.s0_0.y;
    var _S26 : f32 = _S24.s0_0.z;
    var _S27 : f32 = _S24.s1_0.x;
    var _S28 : mat3x3<f32> = mat3x3<f32>(vec3<f32>(_S24.s0_0.x, _S25, _S26), vec3<f32>(_S25, _S24.s0_0.w, _S27), vec3<f32>(_S26, _S27, _S24.s1_0.y));
    var _S29 : f32 = F_0.proj_0.data_0[i32(0)][i32(0)] * _S12 * 0.5f;
    var _S30 : f32 = F_0.proj_0.data_0[i32(1)][i32(1)] * _S13 * 0.5f;
    var _S31 : f32 = - F_0.proj_0.data_0[i32(2)].w / (_S18 * _S18);
    var _S32 : vec3<f32> = (((vec3<f32>(_S29 / _S18, 0.0f, _S29 * _S15.x * _S31)) * (_S23)));
    var _S33 : vec3<f32> = (((vec3<f32>(0.0f, _S30 / _S18, _S30 * _S15.y * _S31)) * (_S23)));
    var _S34 : f32 = dot(_S32, (((_S28) * (_S32))));
    var _S35 : vec3<f32> = (((_S28) * (_S33)));
    var _S36 : f32 = dot(_S32, _S35);
    var _S37 : f32 = dot(_S33, _S35);
    var _S38 : f32 = _S36 * _S36;
    var _S39 : f32 = _S34 * _S37 - _S38;
    var _S40 : f32 = _S34 + 0.30000001192092896f;
    var _S41 : f32 = _S37 + 0.30000001192092896f;
    var _S42 : f32 = _S40 * _S41 - _S38;
    if((_S39 > 0.0f))
    {
        _S16 = (_S42 > 0.0f);
    }
    else
    {
        _S16 = false;
    }
    if(!_S16)
    {
        return _S9;
    }
    var _S43 : f32 = _S11.w * sqrt(_S39 / _S42);
    if(!(_S43 >= 0.0039215688593685627f))
    {
        return _S9;
    }
    var _S44 : f32 = 0.5f * (_S40 + _S41);
    var _S45 : f32 = ceil(3.0f * sqrt(_S44 + sqrt(max(0.0f, _S44 * _S44 - _S42))));
    if(((_S21 + _S45) < 0.0f))
    {
        _S16 = true;
    }
    else
    {
        _S16 = ((_S21 - _S45) > _S12);
    }
    if(_S16)
    {
        _S16 = true;
    }
    else
    {
        _S16 = ((_S22 + _S45) < 0.0f);
    }
    if(_S16)
    {
        _S16 = true;
    }
    else
    {
        _S16 = ((_S22 - _S45) > _S13);
    }
    if(_S16)
    {
        return _S9;
    }
    var _S46 : Placement_std430_0 = placements_0[_S24.placement_0];
    var _S47 : vec3<f32> = _S14 - - (((F_0.view_0.data_0[i32(3)].xyz) * (_S23)));
    var dir_0 : vec3<f32> = vec3<f32>(dot(_S46.a0_0.xyz, _S47), dot(_S46.a1_0.xyz, _S47), dot(_S46.a2_0.xyz, _S47));
    var dir_1 : vec3<f32> = select(vec3<f32>(0.0f, 0.0f, -1.0f), normalize(dir_0), ((length(dir_0)) > 0.0f));
    var _S48 : f32 = dir_1.x;
    var _S49 : f32 = dir_1.y;
    var _S50 : f32 = dir_1.z;
    var basis_0 : array<f32, i32(16)>;
    basis_0[i32(0)] = 0.0f;
    basis_0[i32(1)] = 0.0f;
    basis_0[i32(2)] = 0.0f;
    basis_0[i32(3)] = 0.0f;
    basis_0[i32(4)] = 0.0f;
    basis_0[i32(5)] = 0.0f;
    basis_0[i32(6)] = 0.0f;
    basis_0[i32(7)] = 0.0f;
    basis_0[i32(8)] = 0.0f;
    basis_0[i32(9)] = 0.0f;
    basis_0[i32(10)] = 0.0f;
    basis_0[i32(11)] = 0.0f;
    basis_0[i32(12)] = 0.0f;
    basis_0[i32(13)] = 0.0f;
    basis_0[i32(14)] = 0.0f;
    basis_0[i32(15)] = 0.0f;
    basis_0[i32(0)] = 0.282094806432724f;
    var _S51 : u32 = u32(_S46.a0_0.w);
    if((_S51 >= u32(1)))
    {
        basis_0[i32(1)] = -0.48860251903533936f * _S49;
        basis_0[i32(2)] = 0.48860251903533936f * _S50;
        basis_0[i32(3)] = -0.48860251903533936f * _S48;
    }
    if((_S51 >= u32(2)))
    {
        basis_0[i32(4)] = 1.0925484895706177f * _S48 * _S49;
        basis_0[i32(5)] = -1.0925484895706177f * _S49 * _S50;
        var _S52 : f32 = _S48 * _S48;
        var _S53 : f32 = _S49 * _S49;
        basis_0[i32(6)] = 0.31539157032966614f * (2.0f * _S50 * _S50 - _S52 - _S53);
        basis_0[i32(7)] = -1.0925484895706177f * _S48 * _S50;
        basis_0[i32(8)] = 0.54627424478530884f * (_S52 - _S53);
    }
    if((_S51 >= u32(3)))
    {
        var _S54 : f32 = 3.0f * _S48 * _S48;
        var _S55 : f32 = _S49 * _S49;
        basis_0[i32(9)] = -0.59004360437393188f * _S49 * (_S54 - _S55);
        basis_0[i32(10)] = 2.8906114101409912f * _S48 * _S49 * _S50;
        var _S56 : f32 = _S48 * _S48;
        var _S57 : f32 = 4.0f * _S50 * _S50 - _S56 - _S55;
        basis_0[i32(11)] = -0.4570457935333252f * _S49 * _S57;
        var _S58 : f32 = 3.0f * _S49 * _S49;
        basis_0[i32(12)] = 0.37317633628845215f * _S50 * (2.0f * _S50 * _S50 - _S54 - _S58);
        basis_0[i32(13)] = -0.4570457935333252f * _S48 * _S57;
        basis_0[i32(14)] = 1.4453057050704956f * _S50 * (_S56 - _S55);
        basis_0[i32(15)] = -0.59004360437393188f * _S48 * (_S56 - _S58);
    }
    var _S59 : vec3<f32> = vec3<f32>(0.5f);
    var k_0 : u32 = u32(0);
    var rgb_0 : vec3<f32> = _S59;
    loop
    {
        var _S60 : u32 = _S51 + u32(1);
        if((k_0 < (_S60 * _S60)))
        {
        }
        else
        {
            break;
        }
        var _S61 : u32 = _S24.sh_0 + u32(3) * k_0;
        var rgb_1 : vec3<f32> = rgb_0 + vec3<f32>(basis_0[k_0]) * vec3<f32>(sh_1[_S61], sh_1[_S61 + u32(1)], sh_1[_S61 + u32(2)]);
        k_0 = k_0 + u32(1);
        rgb_0 = rgb_1;
    }
    var _S62 : vec3<f32> = min(max(rgb_0, _S8), vec3<f32>(1.0f));
    var _S63 : f32 = _S46.a1_0.w;
    if(_S63 == 0.0f)
    {
        rgb_0 = toLinear_0(_S62);
    }
    else
    {
        rgb_0 = _S62;
    }
    if(_S63 == 2.0f)
    {
        rgb_0 = lodLinear_0(rgb_0);
    }
    return Splat_x24init_0(vec2<f32>(_S21, _S22), _S20, _S45, vec3<f32>(_S41 / _S42, - _S36 / _S42, _S40 / _S42), vec4<f32>(rgb_0, _S43));
}

fn elements_0() -> u32
{
    var _S64 : vec2<u32> = vec2<u32>(arrayLength(&order_0), 8);
    return _S64.x;
}

@compute
@workgroup_size(64, 1, 1)
fn project(@builtin(global_invocation_id) id_0 : vec3<u32>)
{
    var _S65 : u32 = id_0.x + id_0.y * u32(65535) * u32(64);
    var _S66 : u32 = elements_0();
    if((_S65 < _S66))
    {
        var _S67 : Splat_0 = projected_0(_S65);
        output_0[_S65].centre_0 = _S67.centre_0;
        output_0[_S65].depth_0 = _S67.depth_0;
        output_0[_S65].radius_0 = _S67.radius_0;
        output_0[_S65].conic_0 = _S67.conic_0;
        output_0[_S65].color_0 = _S67.color_0;
    }
    return;
}

