@binding(2) @group(0) var<storage, read> blocks_0 : array<u32>;

struct _MatrixStorage_float4x4std430_0
{
    @align(16) data_0 : array<vec4<f32>, i32(4)>,
};

struct Placed_std430_0
{
    @align(16) model_0 : _MatrixStorage_float4x4std430_0,
    @align(16) depth_0 : vec4<f32>,
    @align(16) sides_0 : array<vec4<f32>, i32(5)>,
    @align(16) first_0 : u32,
    @align(4) node_0 : u32,
    @align(8) sh_0 : u32,
    @align(4) count_0 : u32,
    @align(16) width_0 : u32,
};

@binding(1) @group(0) var<storage, read> placed_0 : array<Placed_std430_0>;

@binding(0) @group(1) var<storage, read> nodes_0 : array<vec4<f32>>;

@binding(1) @group(1) var<storage, read> reaches_0 : array<f32>;

@binding(3) @group(0) var<storage, read_write> sizes_0 : array<atomic<u32>>;

struct Params_std140_0
{
    @align(16) splits_0 : u32,
    @align(4) pixels_0 : u32,
    @align(8) blocks_1 : u32,
};

@binding(0) @group(0) var<uniform> params_0 : Params_std140_0;
@binding(4) @group(0) var<storage, read_write> state_0 : array<atomic<u32>>;

@binding(2) @group(1) var<storage, read_write> centres_0 : array<vec4<f32>>;

struct Source_std430_0
{
    @align(16) scale_0 : vec3<f32>,
    @align(4) opacity_0 : f32,
    @align(16) rotation_0 : vec4<f32>,
};

@binding(1) @group(1) var<storage, read> sources_0 : array<Source_std430_0>;

struct Shape_std430_0
{
    @align(16) s0_0 : vec4<f32>,
    @align(16) s1_0 : vec2<f32>,
    @align(8) placement_0 : u32,
    @align(4) sh_1 : u32,
};

@binding(3) @group(1) var<storage, read_write> shapes_0 : array<Shape_std430_0>;

fn along_0( row_0 : vec4<f32>,  p_0 : vec3<f32>) -> f32
{
    return row_0.x * p_0.x + row_0.y * p_0.y + row_0.z * p_0.z + row_0.w;
}

@compute
@workgroup_size(256, 1, 1)
fn measure(@builtin(workgroup_id) group_0 : vec3<u32>, @builtin(local_invocation_index) lane_0 : u32)
{
    var _S1 : u32 = group_0.x;
    var _S2 : u32 = blocks_0[_S1];
    var _S3 : u32 = u32(256) * _S1 + lane_0;
    var _S4 : u32 = _S3 - placed_0[_S2].first_0;
    var _S5 : bool;
    if((_S4 > u32(0)))
    {
        _S5 = (_S4 < (placed_0[_S2].count_0));
    }
    else
    {
        _S5 = false;
    }
    var size_0 : u32;
    if(_S5)
    {
        var _S6 : vec4<f32> = nodes_0[placed_0[_S2].node_0 + _S4];
        var _S7 : vec3<f32> = _S6.xyz;
        var _S8 : f32 = along_0(placed_0[_S2].depth_0, _S7);
        if((_S8 > 0.0f))
        {
            size_0 = (bitcast<u32>((_S6.w / _S8)));
        }
        else
        {
            size_0 = u32(2139095040);
        }
        var _S9 : f32 = reaches_0[placed_0[_S2].node_0 + _S4];
        var k_0 : u32 = u32(0);
        loop
        {
            if((k_0 < u32(5)))
            {
            }
            else
            {
                break;
            }
            if(((along_0(placed_0[_S2].sides_0[k_0], _S7)) < (- _S9)))
            {
                size_0 = u32(0);
            }
            k_0 = k_0 + u32(1);
        }
    }
    else
    {
        size_0 = u32(0);
    }
    atomicStore(&(sizes_0[_S3]), size_0);
    return;
}

@compute
@workgroup_size(256, 1, 1)
fn settle(@builtin(workgroup_id) group_1 : vec3<u32>, @builtin(local_invocation_index) lane_1 : u32)
{
    var _S10 : u32 = group_1.x;
    var _S11 : u32 = placed_0[blocks_0[_S10]].first_0;
    var _S12 : u32 = u32(256) * _S10 + lane_1;
    var _S13 : u32 = atomicLoad(&(sizes_0[_S12]));
    var _S14 : u32 = ((_S12 - _S11) >> (u32(1)));
    var size_1 : u32 = _S13;
    var i_0 : u32 = _S14;
    loop
    {
        var _S15 : bool;
        if((i_0 > u32(0)))
        {
            _S15 = (size_1 > (params_0.pixels_0));
        }
        else
        {
            _S15 = false;
        }
        if(_S15)
        {
        }
        else
        {
            break;
        }
        var _S16 : u32 = atomicLoad(&(sizes_0[_S11 + i_0]));
        var _S17 : u32 = min(size_1, _S16);
        var i_1 : u32 = (i_0 >> (u32(1)));
        size_1 = _S17;
        i_0 = i_1;
    }
    atomicStore(&(sizes_0[_S12]), size_1);
    return;
}

@compute
@workgroup_size(256, 1, 1)
fn tally(@builtin(global_invocation_id) gid_0 : vec3<u32>)
{
    var _S18 : u32 = gid_0.x;
    var _S19 : u32 = atomicLoad(&(sizes_0[_S18]));
    var _S20 : u32 = atomicLoad(&(state_0[u32(0)]));
    var _S21 : bool;
    if((_S19 <= (params_0.pixels_0)))
    {
        _S21 = true;
    }
    else
    {
        _S21 = (_S20 >= u32(7));
    }
    if(_S21)
    {
        return;
    }
    var _S22 : u32 = atomicLoad(&(state_0[u32(2)]));
    var _S23 : u32 = u32(3) - _S20;
    var key_0 : u32;
    var place_0 : u32;
    var found_0 : u32;
    if((_S20 >= u32(4)))
    {
        var _S24 : u32 = atomicLoad(&(state_0[u32(2)]));
        if(_S19 != _S24)
        {
            return;
        }
        var _S25 : u32 = ((u32(16777215) - _S18) << (u32(8)));
        var _S26 : u32 = atomicLoad(&(state_0[u32(3)]));
        var _S27 : u32 = u32(7) - _S20;
        key_0 = _S25;
        place_0 = _S27;
        found_0 = _S26;
    }
    else
    {
        key_0 = _S19;
        place_0 = _S23;
        found_0 = _S22;
    }
    var _S28 : u32 = (key_0 >> ((u32(8) * place_0)));
    if(((_S28 >> (u32(8)))) != found_0)
    {
        return;
    }
    var _S29 : u32 = atomicAdd(&(state_0[u32(4) + ((_S28 & (u32(255))))]), u32(1));
    return;
}

@compute
@workgroup_size(1, 1, 1)
fn refine()
{
    var _S30 : u32 = atomicLoad(&(state_0[u32(0)]));
    if((_S30 >= u32(7)))
    {
        return;
    }
    var _S31 : u32 = atomicLoad(&(state_0[u32(0)]));
    if(_S31 == u32(0))
    {
        atomicStore(&(state_0[u32(1)]), params_0.splits_0);
    }
    var digit_0 : u32 = u32(256);
    var i_2 : u32 = u32(256);
    loop
    {
        if((i_2 > u32(0)))
        {
        }
        else
        {
            break;
        }
        var _S32 : u32 = atomicExchange(&(state_0[u32(4) + i_2 - u32(1)]), u32(0));
        if((digit_0 < u32(256)))
        {
            i_2 = i_2 - u32(1);
            continue;
        }
        var _S33 : u32 = atomicLoad(&(state_0[u32(1)]));
        var digit_1 : u32;
        if((_S33 <= _S32))
        {
            digit_1 = i_2 - u32(1);
        }
        else
        {
            var _S34 : u32 = atomicLoad(&(state_0[u32(1)]));
            atomicStore(&(state_0[u32(1)]), _S34 - _S32);
            digit_1 = digit_0;
        }
        digit_0 = digit_1;
        i_2 = i_2 - u32(1);
    }
    if((params_0.splits_0) == u32(0))
    {
        atomicStore(&(state_0[u32(2)]), u32(4294967295));
        atomicStore(&(state_0[u32(0)]), u32(7));
    }
    else
    {
        if(digit_0 == u32(256))
        {
            atomicStore(&(state_0[u32(2)]), params_0.pixels_0 + u32(1));
            atomicStore(&(state_0[u32(0)]), u32(7));
        }
        else
        {
            var _S35 : u32 = atomicLoad(&(state_0[u32(0)]));
            if((_S35 < u32(4)))
            {
                var _S36 : u32 = atomicLoad(&(state_0[u32(2)]));
                atomicStore(&(state_0[u32(2)]), (((_S36 << (u32(8)))) | (digit_0)));
            }
            else
            {
                var _S37 : u32 = atomicLoad(&(state_0[u32(3)]));
                atomicStore(&(state_0[u32(3)]), (((_S37 << (u32(8)))) | (digit_0)));
            }
            var _S38 : u32 = atomicLoad(&(state_0[u32(0)]));
            atomicStore(&(state_0[u32(0)]), _S38 + u32(1));
        }
    }
    return;
}

fn divided_0( slot_0 : u32) -> bool
{
    var _S39 : u32 = atomicLoad(&(sizes_0[slot_0]));
    var _S40 : u32 = atomicLoad(&(state_0[u32(2)]));
    var _S41 : bool;
    if((_S39 > _S40))
    {
        _S41 = true;
    }
    else
    {
        var _S42 : u32 = atomicLoad(&(state_0[u32(2)]));
        if(_S39 == _S42)
        {
            var _S43 : u32 = u32(16777215) - slot_0;
            var _S44 : u32 = atomicLoad(&(state_0[u32(3)]));
            _S41 = (_S43 >= _S44);
        }
        else
        {
            _S41 = false;
        }
    }
    return _S41;
}

fn kept_0( j_0 : u32,  slot_1 : u32) -> bool
{
    var _S45 : u32 = placed_0[j_0].first_0;
    var _S46 : u32 = slot_1 - placed_0[j_0].first_0;
    var _S47 : bool;
    if(_S46 == u32(0))
    {
        _S47 = true;
    }
    else
    {
        _S47 = (_S46 >= (u32(2) * placed_0[j_0].count_0));
    }
    if(_S47)
    {
        _S47 = true;
    }
    else
    {
        var _S48 : bool = divided_0(slot_1);
        _S47 = _S48;
    }
    if(_S47)
    {
        return false;
    }
    if(_S46 == u32(1))
    {
        _S47 = true;
    }
    else
    {
        var _S49 : bool = divided_0(_S45 + ((_S46 >> (u32(1)))));
        _S47 = _S49;
    }
    return _S47;
}

var<workgroup> members_0 : array<atomic<u32>, i32(8)>;

fn rank_0( lane_2 : u32,  member_0 : bool) -> u32
{
    var _S50 : u32 = lane_2 / u32(32);
    var _S51 : u32 = (u32(1) << ((lane_2 % u32(32))));
    if(member_0)
    {
        var _S52 : u32 = atomicOr(&(members_0[_S50]), _S51);
    }
    workgroupBarrier();
    var _S53 : u32 = atomicLoad(&(members_0[_S50]));
    var _S54 : u32 = countOneBits((_S53 & ((_S51 - u32(1)))));
    var i_3 : u32 = u32(0);
    var before_0 : u32 = _S54;
    loop
    {
        if((i_3 < _S50))
        {
        }
        else
        {
            break;
        }
        var _S55 : u32 = atomicLoad(&(members_0[i_3]));
        var before_1 : u32 = before_0 + countOneBits(_S55);
        i_3 = i_3 + u32(1);
        before_0 = before_1;
    }
    return before_0;
}

@compute
@workgroup_size(256, 1, 1)
fn count(@builtin(workgroup_id) group_2 : vec3<u32>, @builtin(local_invocation_index) lane_3 : u32)
{
    var _S56 : u32 = group_2.x;
    var _S57 : bool = kept_0(blocks_0[_S56], u32(256) * _S56 + lane_3);
    var _S58 : u32 = rank_0(lane_3, _S57);
    if(lane_3 == u32(255))
    {
        atomicStore(&(state_0[u32(260) + _S56]), _S58 + select(u32(0), u32(1), _S57));
    }
    return;
}

var<workgroup> sums_0 : array<vec2<u32>, i32(256)>;

fn scan_0( lane_4 : u32,  value_0 : vec2<u32>) -> vec2<u32>
{
    var stride_0 : u32 = u32(1);
    var sum_0 : vec2<u32> = value_0;
    loop
    {
        if((stride_0 < u32(256)))
        {
        }
        else
        {
            break;
        }
        sums_0[lane_4] = sum_0;
        workgroupBarrier();
        if((lane_4 >= stride_0))
        {
            sum_0 = sum_0 + sums_0[lane_4 - stride_0];
        }
        workgroupBarrier();
        stride_0 = stride_0 * u32(2);
    }
    sums_0[lane_4] = sum_0;
    workgroupBarrier();
    return sum_0 - value_0;
}

@compute
@workgroup_size(256, 1, 1)
fn prefix(@builtin(local_invocation_index) lane_5 : u32)
{
    var _S59 : u32 = lane_5 * params_0.blocks_1 / u32(256);
    var _S60 : u32 = (lane_5 + u32(1)) * params_0.blocks_1 / u32(256);
    var i_4 : u32 = _S59;
    var total_0 : u32 = u32(0);
    loop
    {
        if((i_4 < _S60))
        {
        }
        else
        {
            break;
        }
        var _S61 : u32 = atomicLoad(&(state_0[u32(260) + i_4]));
        var total_1 : u32 = total_0 + _S61;
        i_4 = i_4 + u32(1);
        total_0 = total_1;
    }
    var _S62 : vec2<u32> = scan_0(lane_5, vec2<u32>(total_0, u32(0)));
    var _S63 : u32 = _S62.x;
    i_4 = _S59;
    var at_0 : u32 = _S63;
    loop
    {
        if((i_4 < _S60))
        {
        }
        else
        {
            break;
        }
        var _S64 : u32 = u32(260) + i_4;
        var _S65 : u32 = atomicLoad(&(state_0[_S64]));
        atomicStore(&(state_0[_S64]), at_0);
        var at_1 : u32 = at_0 + _S65;
        i_4 = i_4 + u32(1);
        at_0 = at_1;
    }
    return;
}

struct Shape_0
{
     s0_0 : vec4<f32>,
     s1_0 : vec2<f32>,
     placement_0 : u32,
     sh_1 : u32,
};

fn Shape_x24init_0( s0_1 : vec4<f32>,  s1_1 : vec2<f32>,  placement_1 : u32,  sh_2 : u32) -> Shape_0
{
    var _S66 : Shape_0;
    _S66.s0_0 = s0_1;
    _S66.s1_0 = s1_1;
    _S66.placement_0 = placement_1;
    _S66.sh_1 = sh_2;
    return _S66;
}

fn elements_0() -> u32
{
    var _S67 : vec2<u32> = vec2<u32>(arrayLength(&centres_0), 16);
    return _S67.x;
}

@compute
@workgroup_size(256, 1, 1)
fn emit(@builtin(workgroup_id) group_3 : vec3<u32>, @builtin(local_invocation_index) lane_6 : u32)
{
    var _S68 : u32 = group_3.x;
    var _S69 : u32 = blocks_0[_S68];
    var _S70 : u32 = u32(256) * _S68 + lane_6;
    var _S71 : bool = kept_0(_S69, _S70);
    var _S72 : u32 = atomicLoad(&(state_0[u32(260) + _S68]));
    var _S73 : u32 = rank_0(lane_6, _S71);
    var _S74 : u32 = _S72 + _S73;
    var _S75 : bool;
    if(!_S71)
    {
        _S75 = true;
    }
    else
    {
        var _S76 : u32 = elements_0();
        _S75 = (_S74 >= _S76);
    }
    if(_S75)
    {
        return;
    }
    var _S77 : u32 = _S70 - placed_0[_S69].first_0;
    var _S78 : Source_std430_0 = sources_0[placed_0[_S69].node_0 + _S77];
    var _S79 : f32 = min(min(_S78.scale_0.x, _S78.scale_0.y), _S78.scale_0.z);
    var _S80 : vec3<f32> = sqrt(_S78.scale_0 * _S78.scale_0 + vec3<f32>((0.20000000298023224f * _S79 * _S79)));
    var _S81 : vec3<f32> = _S78.scale_0 / _S80;
    var _S82 : f32 = _S78.rotation_0.y;
    var _S83 : f32 = _S82 * _S82;
    var _S84 : f32 = _S78.rotation_0.z;
    var _S85 : f32 = _S84 * _S84;
    var _S86 : f32 = _S78.rotation_0.x;
    var _S87 : f32 = _S86 * _S82;
    var _S88 : f32 = _S78.rotation_0.w;
    var _S89 : f32 = _S88 * _S84;
    var _S90 : f32 = _S86 * _S84;
    var _S91 : f32 = _S88 * _S82;
    var _S92 : f32 = _S86 * _S86;
    var _S93 : f32 = _S82 * _S84;
    var _S94 : f32 = _S88 * _S86;
    var _S95 : mat4x4<f32> = mat4x4<f32>(placed_0[_S69].model_0.data_0[i32(0)][i32(0)], placed_0[_S69].model_0.data_0[i32(0)][i32(1)], placed_0[_S69].model_0.data_0[i32(0)][i32(2)], placed_0[_S69].model_0.data_0[i32(0)][i32(3)], placed_0[_S69].model_0.data_0[i32(1)][i32(0)], placed_0[_S69].model_0.data_0[i32(1)][i32(1)], placed_0[_S69].model_0.data_0[i32(1)][i32(2)], placed_0[_S69].model_0.data_0[i32(1)][i32(3)], placed_0[_S69].model_0.data_0[i32(2)][i32(0)], placed_0[_S69].model_0.data_0[i32(2)][i32(1)], placed_0[_S69].model_0.data_0[i32(2)][i32(2)], placed_0[_S69].model_0.data_0[i32(2)][i32(3)], placed_0[_S69].model_0.data_0[i32(3)][i32(0)], placed_0[_S69].model_0.data_0[i32(3)][i32(1)], placed_0[_S69].model_0.data_0[i32(3)][i32(2)], placed_0[_S69].model_0.data_0[i32(3)][i32(3)]);
    var _S96 : mat3x3<f32> = transpose((((mat3x3<f32>(_S95[i32(0)].xyz, _S95[i32(1)].xyz, _S95[i32(2)].xyz)) * (mat3x3<f32>(vec3<f32>(1.0f - 2.0f * (_S83 + _S85), 2.0f * (_S87 + _S89), 2.0f * (_S90 - _S91)) * vec3<f32>(_S80.x), vec3<f32>(2.0f * (_S87 - _S89), 1.0f - 2.0f * (_S92 + _S85), 2.0f * (_S93 + _S94)) * vec3<f32>(_S80.y), vec3<f32>(2.0f * (_S90 + _S91), 2.0f * (_S93 - _S94), 1.0f - 2.0f * (_S92 + _S83)) * vec3<f32>(_S80.z))))));
    centres_0[_S74] = vec4<f32>((((_S95) * (vec4<f32>(nodes_0[placed_0[_S69].node_0 + _S77].xyz, 1.0f)))).xyz, _S78.opacity_0 * select(1.0f, _S81.x * _S81.y * _S81.z, (_S79 > 0.0f)));
    var _S97 : vec3<f32> = _S96[i32(0)];
    var _S98 : Shape_0 = Shape_x24init_0(vec4<f32>(dot(_S97, _S97), dot(_S96[i32(0)], _S96[i32(1)]), dot(_S96[i32(0)], _S96[i32(2)]), dot(_S96[i32(1)], _S96[i32(1)])), vec2<f32>(dot(_S96[i32(1)], _S96[i32(2)]), dot(_S96[i32(2)], _S96[i32(2)])), _S69, placed_0[_S69].sh_0 + _S77 * placed_0[_S69].width_0);
    shapes_0[_S74].s0_0 = _S98.s0_0;
    shapes_0[_S74].s1_0 = _S98.s1_0;
    shapes_0[_S74].placement_0 = _S98.placement_0;
    shapes_0[_S74].sh_1 = _S98.sh_1;
    return;
}

