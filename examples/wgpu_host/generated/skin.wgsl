struct Params_std140_0
{
    @align(16) vertexCount_0 : u32,
    @align(4) stride_0 : u32,
    @align(8) jointCount_0 : u32,
    @align(4) sourceCount_0 : u32,
    @align(16) flags_0 : u32,
    @align(4) zero_0 : u32,
};

@binding(0) @group(0) var<uniform> params_0 : Params_std140_0;
@binding(2) @group(0) var<storage, read> indices_0 : array<u32>;

@binding(3) @group(0) var<storage, read> bindData_0 : array<f32>;

@binding(4) @group(0) var<storage, read> pose_0 : array<f32>;

@binding(1) @group(0) var<storage, read_write> vertices_0 : array<f32>;

fn vec3At_0( base_0 : u32) -> vec3<f32>
{
    return vec3<f32>(pose_0[base_0], pose_0[base_0 + u32(1)], pose_0[base_0 + u32(2)]);
}

fn exact_0( v_0 : vec3<f32>) -> vec3<f32>
{
    return (bitcast<vec3<f32>>((((bitcast<vec3<u32>>((v_0))) | (vec3<u32>(params_0.zero_0))))));
}

fn linearPart_0( j_0 : u32,  v_1 : vec3<f32>) -> vec3<f32>
{
    var _S1 : u32 = u32(16) * j_0;
    return exact_0(vec3At_0(_S1) * vec3<f32>(v_1.x)) + exact_0(vec3At_0(_S1 + u32(4)) * vec3<f32>(v_1.y)) + exact_0(vec3At_0(_S1 + u32(8)) * vec3<f32>(v_1.z));
}

fn translation_0( j_1 : u32) -> vec3<f32>
{
    return vec3At_0(u32(16) * j_1 + u32(12));
}

@compute
@workgroup_size(64, 1, 1)
fn skin(@builtin(global_invocation_id) id_0 : vec3<u32>)
{
    var _S2 : u32 = id_0.x;
    if((_S2 >= (params_0.vertexCount_0)))
    {
        return;
    }
    var _S3 : u32 = indices_0[_S2];
    if(_S3 == u32(4294967295))
    {
        return;
    }
    var _S4 : u32 = params_0.jointCount_0;
    var _S5 : bool = (((params_0.flags_0) & (u32(1)))) != u32(0);
    var _S6 : bool = (((params_0.flags_0) & (u32(2)))) != u32(0);
    var _S7 : u32 = params_0.vertexCount_0 + _S3;
    var _S8 : u32 = indices_0[_S7];
    var _S9 : u32 = indices_0[_S7 + u32(1)];
    var _S10 : u32 = params_0.vertexCount_0 + params_0.sourceCount_0 + u32(1);
    var _S11 : u32 = u32(3) * _S3;
    var q_0 : vec3<f32> = vec3<f32>(bindData_0[_S11], bindData_0[_S11 + u32(1)], bindData_0[_S11 + u32(2)]);
    var _S12 : u32 = u32(32) * params_0.jointCount_0;
    var q_1 : vec3<f32>;
    if(_S6)
    {
        q_1 = q_0 + vec3At_0(_S12 + _S11);
    }
    else
    {
        q_1 = q_0;
    }
    var _S13 : u32 = u32(3) * (params_0.sourceCount_0 + _S2);
    var _S14 : vec3<f32> = vec3<f32>(0.0f);
    var _S15 : vec3<f32> = select(_S14, vec3<f32>(bindData_0[_S13], bindData_0[_S13 + u32(1)], bindData_0[_S13 + u32(2)]), _S5);
    var _S16 : bool = (_S8 < _S9);
    var p_0 : vec3<f32>;
    var n_0 : vec3<f32>;
    if(_S16)
    {
        var k_0 : u32 = _S8;
        p_0 = _S14;
        n_0 = _S14;
        loop
        {
            if((k_0 < _S9))
            {
            }
            else
            {
                break;
            }
            var _S17 : u32 = _S10 + u32(2) * k_0;
            var _S18 : u32 = indices_0[_S17];
            if((_S18 >= _S4))
            {
                k_0 = k_0 + u32(1);
                continue;
            }
            var _S19 : vec3<f32> = vec3<f32>((bitcast<f32>((indices_0[_S17 + u32(1)]))));
            var n_1 : vec3<f32> = n_0 + exact_0(linearPart_0(_S4 + _S18, _S15) * _S19);
            p_0 = p_0 + exact_0((linearPart_0(_S18, q_1) + translation_0(_S18)) * _S19);
            n_0 = n_1;
            k_0 = k_0 + u32(1);
        }
    }
    else
    {
        p_0 = q_1;
        n_0 = _S14;
    }
    if(_S6)
    {
        p_0 = p_0 + vec3At_0(_S12 + u32(3) * (params_0.sourceCount_0 + _S3));
    }
    var _S20 : u32 = _S2 * params_0.stride_0;
    vertices_0[_S20] = p_0.x;
    vertices_0[_S20 + u32(1)] = p_0.y;
    vertices_0[_S20 + u32(2)] = p_0.z;
    if(_S5)
    {
        var _S21 : vec3<f32> = exact_0(n_0 * n_0);
        var _S22 : f32 = sqrt(_S21.x + _S21.y + _S21.z);
        var _S23 : bool;
        if(_S16)
        {
            _S23 = (_S22 > 0.0f);
        }
        else
        {
            _S23 = false;
        }
        if(_S23)
        {
            _S23 = (((bitcast<u32>((_S22))) & (u32(2139095040)))) != u32(2139095040);
        }
        else
        {
            _S23 = false;
        }
        var unit_0 : vec3<f32>;
        if(_S23)
        {
            unit_0 = n_0 * vec3<f32>((1.0f / _S22));
        }
        else
        {
            unit_0 = _S15;
        }
        vertices_0[_S20 + u32(3)] = unit_0.x;
        vertices_0[_S20 + u32(4)] = unit_0.y;
        vertices_0[_S20 + u32(5)] = unit_0.z;
    }
    return;
}

